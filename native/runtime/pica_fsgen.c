/* A pixel shader of its own for each material's setup (phones): shaders/pica.frag with the setup written in front of it as
 * plain constants (FIXED), compiled here with libshaderc, in place of the one shader with specialization constants that
 * pica_vk.c's pipelines use elsewhere.
 *
 * Why (2026-12-29, Galaxy S23+, Adreno 740, Qualcomm's compiler E031.41.03.36): that compiler does not work out
 * specialization constants properly. Lighting built in through them crashed it (#37, #58: a light's registers read at an
 * index made of a constant, the vector's component too) or, with that index written out, came out as wrong code: 40 of 60
 * materials' pictures differed, on a GeForce none. So lighting read the registers for every pixel there, half of the GPU's
 * time in World 3-2. With plain constants there is nothing left for it to work out: all 369 setups of a long play compile,
 * their pictures are those of the shader it replaces (60 of 60 compared byte for byte), drawing a lit material took about
 * a fifth of the GPU's time, and its pipeline 14 to 34 ms to compile instead of about 200.
 *
 * The modules are kept by setup (many pipelines differ only in blending); nothing is saved: pica_vk.c's preload makes them
 * again from its keys (369 of them 0.55 s on that phone, on six threads). Called on the pipeline threads. */
#include "pica_int.h"
#include <vulkan/vulkan.h>
#include "vk_compile.h"
#include "vk_rp.h"
#include "pica_fsgen.h"
#ifdef _WIN32
#include <windows.h>
#define dlopen(name, flags) ((void *)LoadLibraryA(name))
#define dlsym(h, name) ((void *)GetProcAddress((HMODULE)(h), name))
#else
#include <dlfcn.h>
#endif
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char frag_text[] =
#include "pica.frag.glsl.inc"
;

/* libshaderc's C API, the part used (as pica_vsgen.c, whose own text is the version of the saved vertex shaders: it is
   left alone) */
static void *(*sc_compiler_new)(void), *(*sc_options_new)(void);
static void (*sc_set_opt)(void *, int), (*sc_set_env)(void *, int, uint32_t), (*sc_release)(void *);
static void *(*sc_compile)(void *, const char *, size_t, int, const char *, const char *, void *);
static size_t (*sc_length)(void *);
static const char *(*sc_bytes)(void *), *(*sc_error)(void *);
static int (*sc_status)(void *);
static int usable;

static void load(void) {
#if defined(__APPLE__)
    const char *names[] = { "@executable_path/../Frameworks/libshaderc_shared.1.dylib", "libshaderc_shared.1.dylib", "libshaderc_shared.dylib" };
#else
    const char *names[] = { "libshaderc.so.1", "libshaderc_shared.so.1", "libshaderc_shared.so", "libshaderc.so", "shaderc_shared.dll", "libshaderc_shared.dll" };
#endif
    void *h = NULL;
    for (size_t i = 0; i < sizeof names / sizeof *names && !h; i++) h = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
    if (!h) return;
    const struct { void *var; const char *name; } sym[] = {
        { &sc_compiler_new, "shaderc_compiler_initialize" }, { &sc_options_new, "shaderc_compile_options_initialize" },
        { &sc_set_opt, "shaderc_compile_options_set_optimization_level" }, { &sc_set_env, "shaderc_compile_options_set_target_env" },
        { &sc_compile, "shaderc_compile_into_spv" }, { &sc_length, "shaderc_result_get_length" }, { &sc_bytes, "shaderc_result_get_bytes" },
        { &sc_status, "shaderc_result_get_compilation_status" }, { &sc_error, "shaderc_result_get_error_message" }, { &sc_release, "shaderc_result_release" } };
    for (size_t i = 0; i < sizeof sym / sizeof *sym; i++) if (!(*(void **)sym[i].var = dlsym(h, sym[i].name))) return;
    usable = 1;
}
int pica_fsgen_usable(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, load);
    return usable;
}

/* the setup as the shader's constants: pica.frag's constant_id 0 to 37, in order */
static const char *const sc_name[FSGEN_NSC] = {
    "SC_ON", "SC_SRC0", "SC_SRC1", "SC_SRC2", "SC_SRC3", "SC_SRC4", "SC_SRC5", "SC_OPS0", "SC_OPS1", "SC_OPS2", "SC_OPS3", "SC_OPS4", "SC_OPS5",
    "SC_CMB0", "SC_CMB1", "SC_CMB2", "SC_CMB3", "SC_CMB4", "SC_CMB5", "SC_SCL0", "SC_SCL1", "SC_SCL2", "SC_SCL3", "SC_SCL4", "SC_SCL5",
    "SC_BUFCFG", "SC_ALPHA", "SC_TEXEN", "SC_LIGHT", "SC_ZBUF", "SC_LC0", "SC_LC1", "SC_LNUM", "SC_LPERM", "SC_LABS", "SC_LIN", "SC_LSCL", "SC_LCFG" };

static VkShaderModule make(VkDevice dev, int nd, const uint32_t sc[FSGEN_NSC]) {
    static _Thread_local void *compiler, *options;   /* each thread's own */
    if (!compiler) {
        compiler = sc_compiler_new(); options = sc_options_new();
        if (!compiler || !options) { compiler = NULL; return VK_NULL_HANDLE; }
        sc_set_env(options, 0 /* Vulkan */, g_vk_rp ? 1u << 22 | 1u << 12 : 1u << 22 | 3u << 12);   /* 1.1 or 1.3, as the built-in shaders */
        sc_set_opt(options, 0);   /* the driver's compiler does as well with it, and shaderc's optimizer took 280 ms */
    }
    const char *body = strchr(frag_text, '\n') + 1; const size_t bn = sizeof frag_text - 1 - (size_t)(body - frag_text);   /* (after #version) */
    char *text = malloc(bn + 4096); if (!text) return VK_NULL_HANDLE;
    /* the combiner's stages up to the last that does anything (one that passes Previous on as it is does not; stage 0's
       Previous is something else, so it always stays) */
    int stages = 6;
    while (stages > 1 && (sc[stages] & 0xF000Fu) == 0xF000Fu && !(sc[6 + stages] & 0x700Fu) && !(sc[12 + stages] & 0xF000Fu) && !(sc[18 + stages] & 0x30003u)) stages--;
    size_t n = (size_t)sprintf(text, "#version 450\n#define FIXED\n#define FIXED_STAGES %du\n%s%s", stages, nd ? "#define NO_FRAG_DEPTH\n" : "", sc[28] ? "#define FIXED_LIT\n" : "");
    for (int i = 0; i < FSGEN_NSC; i++) n += (size_t)sprintf(text + n, "#define %s %uu\n", sc_name[i], sc[i]);
    memcpy(text + n, body, bn); n += bn;
    VkShaderModule m = VK_NULL_HANDLE;
    void *r = sc_compile(compiler, text, n, 1 /* fragment */, "pica.frag", "main", options);
    if (r && !sc_status(r)) {
        const VkShaderModuleCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sc_length(r), .pCode = (const uint32_t *)sc_bytes(r) };
        vk_compile_lock();
        if (vkCreateShaderModule(dev, &ci, NULL, &m)) m = VK_NULL_HANDLE;
        vk_compile_unlock();
    }
    if (!m) {
        static int told;   /* (a data race at worst prints it twice) */
        if (!told) { told = 1; fprintf(stderr, "pica_fsgen: a material's pixel shader could not be made (the general one draws it): %s\n", r ? sc_error(r) : "no result"); }
    }
    if (r) sc_release(r);
    free(text);
    return m;
}

/* the modules made, by setup; one being made is waited for (another blend state's pipeline asks for the same) */
#define HN 4096
typedef struct Fs { struct Fs *next; int nd, ready; uint32_t sc[FSGEN_NSC]; VkShaderModule m; } Fs;
static Fs *table[HN]; static int count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t made = PTHREAD_COND_INITIALIZER;

VkShaderModule pica_fsgen_module(VkDevice dev, int nd, const uint32_t sc[FSGEN_NSC]) {
    if (!pica_fsgen_usable()) return VK_NULL_HANDLE;
    uint64_t h = 0xCBF29CE484222325ull ^ (uint64_t)(nd != 0);
    for (int i = 0; i < FSGEN_NSC; i++) { h ^= sc[i]; h *= 0x100000001B3ull; h ^= h >> 29; }
    Fs **slot = &table[h & (HN - 1)];
    pthread_mutex_lock(&lock);
    for (Fs *e = *slot; e; e = e->next) if (e->nd == (nd != 0) && !memcmp(e->sc, sc, sizeof e->sc)) {
        while (!e->ready) pthread_cond_wait(&made, &lock);
        pthread_mutex_unlock(&lock);
        return e->m;
    }
    Fs *e = calloc(1, sizeof *e);
    if (e) { e->nd = nd != 0; memcpy(e->sc, sc, sizeof e->sc); e->next = *slot; *slot = e; count++; }
    pthread_mutex_unlock(&lock);
    if (!e) return VK_NULL_HANDLE;
    const VkShaderModule m = make(dev, nd, sc);
    pthread_mutex_lock(&lock);
    e->m = m; e->ready = 1;
    pthread_cond_broadcast(&made);
    pthread_mutex_unlock(&lock);
    return m;
}
int pica_fsgen_count(void) { pthread_mutex_lock(&lock); const int n = count; pthread_mutex_unlock(&lock); return n; }
