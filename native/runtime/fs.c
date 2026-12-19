/* fs:USER: archives and files (from Woohoo! Flight School).
 *   0x3 SelfNCCH  -> the RomFS level-3 image read straight out of the dump (g_dump at g_romfs_offset, main.c; a
 *                   compressed dump through its frames, dump.c; the SDK walks its tables itself)
 *   0x4 SaveData, 0x6/0x7 ExtSaveData, 0x9 SDMC -> host folders under $PWR_SAVE_DIR (default ./save)
 * File and directory handles are sessions answering the File/Directory command sets. The SaveData archive's changes
 * (writes, sizes, files made or deleted, its format) are marked for save sync (nl/save_sync.cpp), which sends the save
 * once they stop. */
#define _GNU_SOURCE
#include "kernel.h"
#include "runtime.h"
#include "dump.h"
#include "nl/nl.h"
#include "recomp_saves/recomp_saves_c.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
void nl_romfs_note_read(uint64_t offset, uint64_t length);   /* nl/layered_fs.cpp: the log's "where:" lines (the packages read) */
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(path, mode) _mkdir(path)
#endif

#define HDR(id, normal, translate) (((uint32_t)(id) << 16) | ((normal) << 6) | (translate))
#define RES_NOT_FOUND   0xC8804478u
#define RES_EXISTS      0xC82044BEu
#define RES_ARCH_NOT_FOUND 0xC8804464u
#define RES_UNSUPPORTED 0xE0C04702u
#define RES_NOT_FORMATTED 0xC8A04554u   /* save data never formatted (GetFormatInfo) */
static uint32_t fs_priority;           /* SetPriority / GetPriority */

const char *g_romfs_path;          /* the dump */
uint64_t g_romfs_offset, g_romfs_size; /* its RomFS level-3 image */

typedef struct { uint32_t id; char root[1024]; } Archive;   /* root empty = SelfNCCH */
#define MAX_ARCH 32
static Archive archives[MAX_ARCH];

typedef struct { FILE *f; int romfs, write; char path[1600]; int ropen; int save; } FsFile;   /* path, write: to open it
    again (save states); the RomFS has no FILE: it reads through the game file's handle (g_dump, dump.c), ropen while
    open; save: a SaveData file (its changes marked for save sync) */
typedef struct { DIR *d; char path[1200]; } FsDir;

/* Online co-op's guest (nl/coop_net.c): the host's game saves into a folder beside the player's own saves */
static char online_root[1100];
int g_fs_foreign;
static const char *own_root(void) { const char *s = getenv("PWR_SAVE_DIR"); return s ? s : "save"; }
static const char *save_root(void) { return online_root[0] ? online_root : own_root(); }

/* A host path as a save state has it: "@save/..." under the saves' folder, "@system/<file>" one of the port's own
   system files, so a state names no folder of the computer it was made on and loads on another. */
extern int sysdata_path(const char *name, char *out, size_t n);
static void path_out(const char *path, char *out, size_t n) {
    const char *root = save_root(); const size_t len = strlen(root);
    memset(out, 0, n);
    if (!strncmp(path, root, len) && path[len] == '/') { snprintf(out, n, "@save%s", path + len); return; }
    const char *base = strrchr(path, '/'), *back = strrchr(path, '\\');
    if (back && (!base || back > base)) base = back;
    if (base && strlen(base) > 11 && !strcmp(base + strlen(base) - 10, ".app.romfs")) { snprintf(out, n, "@system/%s", base + 1); return; }
    snprintf(out, n, "%s", path);
}
static void path_in(char *path, size_t n) {
    char p[1700];
    path[n - 1] = 0;
    if (!path[0]) return;
    const int dots = strstr(path, "..") != NULL || strchr(path, ':') != NULL;
    if (!strncmp(path, "@save/", 6) && !dots) { snprintf(p, sizeof p, "%s%s", save_root(), path + 5); snprintf(path, n, "%s", p); return; }
    if (!strncmp(path, "@system/", 8) && !strchr(path + 8, '/') && !strchr(path + 8, '\\') && sysdata_path(path + 8, p, sizeof p)) { snprintf(path, n, "%s", p); return; }
    if (g_fs_foreign) { fprintf(stderr, "svc: fs: a path in the other computer's game left out\n"); path[0] = 0; }
}

/* (#31) Save data with files in it but no .format (`format`: its path) was brought in without one: a 3DS emulator keeps
   it beside the save's folder (00000001.metadata), a Checkpoint or JKSM backup has none, and a GameData.bin can be
   copied in by hand. GetFormatInfo would call it never formatted, and the game would format it, starting a new save in
   place of the one brought in. It gets the format the game gives its save data instead (Super Mario 3D Land's
   FormatSaveData: 512 blocks, no folders, 1 file, duplicate data; written as FormatSaveData writes it below). */
static void save_format_missing(const char *format) {
    char dir[1100]; snprintf(dir, sizeof dir, "%s/savedata", save_root());
    DIR *d = opendir(dir); struct dirent *e; int files = 0;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char q[1400]; struct stat st; snprintf(q, sizeof q, "%s/%s", dir, e->d_name);
        if (!stat(q, &st) && S_ISREG(st.st_mode)) files++;
    }
    if (d) closedir(d);
    if (!files) return;   /* (none: a first start, which the game formats itself) */
    static const uint32_t info[4] = { 512 * 0x200u, 0, 1, 1 };
    recomp_saves_write_begin();
    FILE *f = fopen(format, "wb"); if (f) { fwrite(info, sizeof info, 1, f); fclose(f); }
    recomp_saves_write_end();
    fprintf(stderr, "svc: fs: the save data had no format (brought in without it): given the game's own, so it is kept\n");
}

static void mkdirs(const char *p) {
    char tmp[1200]; snprintf(tmp, sizeof tmp, "%s", p);
    for (char *q = tmp + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(tmp, 0755); *q = '/'; }
    mkdir(tmp, 0755);
}

/* FS path (type, size, guest pointer) -> host string. type: 1 empty, 2 binary, 3 ASCII, 4 UTF-16 */
static void fs_path(uint32_t type, uint32_t size, uint32_t ptr, char *out, size_t cap) {
    out[0] = 0;
    if (type == 3) { snprintf(out, cap, "%.*s", (int)size, (const char *)(g_mem + ptr)); }
    else if (type == 4) {
        size_t o = 0;
        for (uint32_t i = 0; i + 1 < size && o + 4 < cap; i += 2) {
            uint32_t ch = rd16(ptr + i); if (!ch) break;
            if (ch < 0x80) out[o++] = (char)ch;
            else if (ch < 0x800) { out[o++] = (char)(0xc0 | ch >> 6); out[o++] = (char)(0x80 | (ch & 63)); }
            else { out[o++] = (char)(0xe0 | ch >> 12); out[o++] = (char)(0x80 | ((ch >> 6) & 63)); out[o++] = (char)(0x80 | (ch & 63)); }
        }
        out[o] = 0;
    } else if (type == 2) {   /* binary: hex-encode so it can name a folder */
        size_t o = 0; for (uint32_t i = 0; i < size && o + 3 < cap; i++) o += (size_t)snprintf(out + o, cap - o, "%02x", rd8(ptr + i));
    }
}

static uint32_t open_archive(uint32_t id, uint32_t ptype, uint32_t psize, uint32_t pptr, uint64_t *handle) {
    int slot = -1;
    for (int i = 1; i < MAX_ARCH; i++) if (!archives[i].id) { slot = i; break; }
    if (slot < 0) return RES_UNSUPPORTED;
    Archive *a = &archives[slot]; a->id = id; a->root[0] = 0;
    if (id == 0x2345678Au && ptype == 2 && psize >= 8) {   /* NCCH: a system title's RomFS, by its title id (binary path) */
        const uint64_t title = rd32(pptr) | (uint64_t)rd32(pptr + 4) << 32;
        extern int sysdata_path(const char *name, char *out, size_t n);
        /* the system data the game opens: the Mii data (Super Mario 3D Land opens it at the start, and stops when it
           cannot), the NG bad word list; the open-source ones (externals/open_source_archives, sysdata.c's search) */
        const char *file = title == 0x0004009B00010202ull ? "mii.app.romfs" : title == 0x000400DB00010302ull ? "bad_word_list.app.romfs" : NULL;
        if (file && sysdata_path(file, a->root, sizeof a->root)) {
            *handle = (uint64_t)slot;
            k_trace("fs: OpenArchive NCCH %016llx -> %s", (unsigned long long)title, a->root);
            return RES_OK;
        }
        a->id = 0;
        fprintf(stderr, "svc: fs: system title %016llx not available\n", (unsigned long long)title);
        return RES_ARCH_NOT_FOUND;
    }
    if (id != 3) {
        char sub[512]; fs_path(ptype, psize, pptr, sub, sizeof sub);
        const char *kind = id == 4 ? "savedata" : id == 9 ? "sdmc" : (id == 6 || id == 7) ? "extdata" : NULL;
        if (!kind) { a->id = 0; fprintf(stderr, "svc: fs: archive id %#x (path %s) not supported\n", id, sub); return RES_UNSUPPORTED; }
        snprintf(a->root, sizeof a->root, "%s/%s%s%s", save_root(), kind, sub[0] ? "/" : "", sub);
        mkdirs(a->root);
    }
    *handle = (uint64_t)slot;
    k_trace("fs: OpenArchive id=%x -> %d root=%s", id, slot, a->root[0] ? a->root : "(romfs)");
    return RES_OK;
}

static void file_handle(KThread *t, uint32_t *cmd, KObject *s);
static void dir_handle(KThread *t, uint32_t *cmd, KObject *s);
static const Service file_service = { "fs:file", file_handle };
static const Service dir_service = { "fs:dir", dir_handle };

/* open a file in an archive; returns result and a session handle */
static uint32_t open_file(Archive *a, uint32_t ptype, uint32_t psize, uint32_t pptr, uint32_t flags, uint32_t *out) {
    FsFile *ff = calloc(1, sizeof *ff);
    if (a->id == 0x2345678Au) {   /* a system title's RomFS image (open_archive put its file in root); read-only */
        ff->f = fopen(a->root, "rb");
        snprintf(ff->path, sizeof ff->path, "%s", a->root);
        if (!ff->f) { free(ff); return RES_NOT_FOUND; }
    } else if (a->id == 3) {
        /* SelfNCCH: the binary file path selects RomFS (type 0); other NCCH parts are not needed by the game */
        ff->romfs = 1; ff->ropen = 1;
        if (!g_dump) { free(ff); fprintf(stderr, "svc: fs: cannot open the RomFS in %s\n", g_romfs_path ? g_romfs_path : "(no dump)"); return RES_NOT_FOUND; }
    } else {
        char rel[512], p[1600]; fs_path(ptype, psize, pptr, rel, sizeof rel);
        snprintf(p, sizeof p, "%s%s", a->root, rel);
        int create = flags & 4, write = flags & 2;
        size_t pl = strlen(p);
        ff->save = a->id == 4 && !online_root[0];   /* (an online host's saves are not the player's: no save sync) */
        ff->f = fopen(p, write ? "r+b" : "rb");
        if (!ff->f && create) {   /* (a save file made: marked for save sync, as each change below) */
            if (ff->save) recomp_saves_write_begin();
            ff->f = fopen(p, "w+b");
            if (ff->save) recomp_saves_write_end();
        }
        snprintf(ff->path, sizeof ff->path, "%s", p); ff->write = write != 0;
        k_trace("fs: OpenFile %s flags=%x -> %s", p, flags, ff->f ? "ok" : "not found");
        if (!ff->f) { free(ff); return RES_NOT_FOUND; }
    }
    KObject *o = k_alloc(KO_SESSION); o->svc = &file_service; o->svc_state = ff;
    *out = k_new_handle(o);
    return RES_OK;
}

static Archive *arch(uint32_t lo) { return lo > 0 && lo < MAX_ARCH && archives[lo].id ? &archives[lo] : NULL; }

static void host_path(Archive *a, uint32_t ptype, uint32_t psize, uint32_t pptr, char *p, size_t cap) {
    char rel[512]; fs_path(ptype, psize, pptr, rel, sizeof rel); snprintf(p, cap, "%s%s", a->root, rel);
}

void fs_user_handle(KThread *t, uint32_t *cmd, KObject *s) {
    (void)t; (void)s;
    uint32_t id = cmd[0] >> 16;
    switch (id) {
    case 0x801: cmd[0] = HDR(0x801, 1, 0); cmd[1] = RES_OK; return;                                /* Initialize */
    case 0x839: cmd[0] = HDR(0x839, 1, 0); cmd[1] = RES_OK; return;                                /* InitializeWithSdkVersion */
    case 0x861: cmd[0] = HDR(0x861, 1, 0); cmd[1] = RES_OK; return;                                /* InitializeWithSDKVersion (the Korean and Taiwanese games' newer SDK) */
    case 0x802: {                                                                                  /* OpenFile */
        Archive *a = arch(cmd[2]); uint32_t h = 0, r = a ? open_file(a, cmd[4], cmd[5], cmd[9], cmd[6], &h) : RES_ARCH_NOT_FOUND;
        cmd[0] = HDR(0x802, 1, 2); cmd[1] = r; cmd[2] = 0x10; cmd[3] = h; return;
    }
    case 0x803: {                                                                                  /* OpenFileDirectly */
        uint64_t ah; uint32_t h = 0;
        uint32_t r = open_archive(cmd[2], cmd[3], cmd[4], cmd[10], &ah);
        if (r == RES_OK) { r = open_file(&archives[ah], cmd[5], cmd[6], cmd[12], cmd[7], &h); archives[ah].id = 0; }
        cmd[0] = HDR(0x803, 1, 2); cmd[1] = r; cmd[2] = 0x10; cmd[3] = h; return;
    }
    case 0x804: {                                                                                  /* DeleteFile */
        Archive *a = arch(cmd[2]); char p[1600]; if (a) host_path(a, cmd[4], cmd[5], cmd[7], p, sizeof p);
        const int save = a && a->id == 4 && !online_root[0];
        if (save) recomp_saves_write_begin();
        const int ok = a && !remove(p);
        if (save) recomp_saves_write_end();
        cmd[0] = HDR(0x804, 1, 0); cmd[1] = ok ? RES_OK : RES_NOT_FOUND; return;
    }
    case 0x806: case 0x809: {                                                                      /* DeleteDirectory / CreateDirectory */
        Archive *a = arch(cmd[2]); char p[1600]; if (a) host_path(a, cmd[4], cmd[5], id == 0x806 ? cmd[7] : cmd[8], p, sizeof p);
        int ok = a && (id == 0x806 ? rmdir(p) == 0 : (mkdir(p, 0755) == 0 || errno == EEXIST));
        cmd[0] = HDR(id, 1, 0); cmd[1] = ok ? RES_OK : RES_NOT_FOUND; return;
    }
    case 0x808: {                                                                                  /* CreateFile(size) */
        Archive *a = arch(cmd[2]); char p[1600]; uint32_t r = RES_ARCH_NOT_FOUND;
        if (a) {
            host_path(a, cmd[4], cmd[5], cmd[10], p, sizeof p);
            FILE *f = fopen(p, "rb");
            if (f) { fclose(f); r = RES_EXISTS; }
            else {
                if (a->id == 4 && !online_root[0]) recomp_saves_write_begin();
                if ((f = fopen(p, "wb"))) { uint64_t sz = cmd[7] | ((uint64_t)cmd[8] << 32); if (sz) { fseek(f, (long)sz - 1, SEEK_SET); fputc(0, f); } fclose(f); r = RES_OK; }
                if (a->id == 4 && !online_root[0]) recomp_saves_write_end();
            }
            k_trace("fs: CreateFile %s -> %x", p, r);
        }
        cmd[0] = HDR(0x808, 1, 0); cmd[1] = r; return;
    }
    case 0x80B: {                                                                                  /* OpenDirectory */
        Archive *a = arch(cmd[1]); uint32_t h = 0, r = RES_NOT_FOUND;
        if (a) {
            FsDir *fd = calloc(1, sizeof *fd); host_path(a, cmd[3], cmd[4], cmd[6], fd->path, sizeof fd->path);
            fd->d = opendir(fd->path);
            if (fd->d) { KObject *o = k_alloc(KO_SESSION); o->svc = &dir_service; o->svc_state = fd; h = k_new_handle(o); r = RES_OK; }
            else free(fd);
        }
        cmd[0] = HDR(0x80B, 1, 2); cmd[1] = r; cmd[2] = 0x10; cmd[3] = h; return;
    }
    case 0x80C: {                                                                                  /* OpenArchive */
        uint64_t ah = 0; uint32_t r = open_archive(cmd[1], cmd[2], cmd[3], cmd[5], &ah);
        cmd[0] = HDR(0x80C, 3, 0); cmd[1] = r; cmd[2] = (uint32_t)ah; cmd[3] = (uint32_t)(ah >> 32); return;
    }
    case 0x80D: cmd[0] = HDR(0x80D, 1, 0); cmd[1] = RES_OK; return;                                /* ControlArchive (commit) */
    case 0x80E: { Archive *a = arch(cmd[1]); if (a) a->id = 0; cmd[0] = HDR(0x80E, 1, 0); cmd[1] = RES_OK; return; }  /* CloseArchive */
    case 0x80F: { char p[1100]; snprintf(p, sizeof p, "%s/savedata", save_root()); mkdirs(p);   /* FormatThisUserSaveData */
        cmd[0] = HDR(0x80F, 1, 0); cmd[1] = RES_OK; return; }
    case 0x812: cmd[0] = HDR(0x812, 3, 0); cmd[1] = RES_OK; cmd[2] = 0x10000000; cmd[3] = 0; return;  /* GetFreeBytes */
    case 0x817: cmd[0] = HDR(0x817, 2, 0); cmd[1] = RES_OK; cmd[2] = 0; return;                    /* IsSdmcDetected: no */
    case 0x818: cmd[0] = HDR(0x818, 2, 0); cmd[1] = RES_OK; cmd[2] = 0; return;                    /* IsSdmcWritable */
    case 0x83F: cmd[0] = HDR(0x83F, 1, 0); cmd[1] = RES_OK; return;
    case 0x845: {   /* GetFormatInfo(archive, path) -> total size, folders, files, duplicate data: the save data's, as its
                       FormatSaveData left them (savedata/.format), else "not formatted" and the game formats it */
        char p[1100]; uint32_t info[4] = {0}; FILE *f;
        snprintf(p, sizeof p, "%s/savedata/.format", save_root());
        if (cmd[1] == 4 && !(f = fopen(p, "rb"))) save_format_missing(p);
        else if (cmd[1] == 4) fclose(f);
        if (cmd[1] != 4 || !(f = fopen(p, "rb"))) { cmd[0] = HDR(0x845, 1, 0); cmd[1] = RES_NOT_FORMATTED; return; }
        const size_t got = fread(info, sizeof info, 1, f); fclose(f);
        cmd[0] = HDR(0x845, 5, 0); cmd[1] = got ? RES_OK : RES_NOT_FORMATTED;
        cmd[2] = info[0]; cmd[3] = info[1]; cmd[4] = info[2]; cmd[5] = info[3] & 0xFF; return;
    }
    case 0x84C: {   /* FormatSaveData(archive, path, block size, folders, files, folder buckets, file buckets, duplicate data):
                       the save data emptied, its format kept for GetFormatInfo */
        if (cmd[1] != 4) { fprintf(stderr, "svc: fs: FormatSaveData of archive %#x not supported\n", cmd[1]); cmd[0] = HDR(0x84C, 1, 0); cmd[1] = RES_UNSUPPORTED; return; }
        char p[1100]; snprintf(p, sizeof p, "%s/savedata", save_root()); mkdirs(p);
        recomp_saves_write_begin();   /* (a change of the save, for save sync, as the writes) */
        DIR *d = opendir(p); struct dirent *e;
        while (d && (e = readdir(d))) {   /* the files the old save had (the game writes no folders in it) */
            if (e->d_name[0] == '.') continue;
            char q[1400]; snprintf(q, sizeof q, "%s/%s", p, e->d_name); remove(q);
        }
        if (d) closedir(d);
        const uint32_t info[4] = { cmd[4] * 0x200u, cmd[5], cmd[6], cmd[9] & 0xFF };   /* the size in blocks of 512 bytes */
        snprintf(p + strlen(p), sizeof p - strlen(p), "/.format");
        FILE *f = fopen(p, "wb"); if (f) { fwrite(info, sizeof info, 1, f); fclose(f); }
        recomp_saves_write_end();
        fprintf(stderr, "svc: fs: save data formatted (%u blocks, %u folders, %u files)\n", cmd[4], cmd[5], cmd[6]);
        cmd[0] = HDR(0x84C, 1, 0); cmd[1] = RES_OK; return;
    }
    case 0x862: fs_priority = cmd[1]; cmd[0] = HDR(0x862, 1, 0); cmd[1] = RES_OK; return;          /* SetPriority */
    case 0x863: cmd[0] = HDR(0x863, 2, 0); cmd[1] = RES_OK; cmd[2] = fs_priority; return;          /* GetPriority */
    default:
        fprintf(stderr, "svc: unhandled fs:USER command %08x (replying success)\n", cmd[0]);
        cmd[0] = HDR(id, 1, 0); cmd[1] = RES_OK;
    }
}

/* (#37) A file read lets the game's other threads run meanwhile, as on a 3DS, where the thread asking waits for the FS
   process while the others go on. The music streams' threads read ~16 KB a few times a second each, and while they held
   the run token every thread waited, the frame thread too, for as long as the storage took (a phone's shared storage,
   FUSE: the game file and the game mods there). One read at a time (layered_fs.cpp notes a failure in globals). A save
   state taken meanwhile has the reader in its svc, issued again on load (kernel.c); a load waits for it to come back.
   PWR_FS_READ_HOLDS=1: the token kept, as before. */
static pthread_mutex_t read_lock = PTHREAD_MUTEX_INITIALIZER;
static int read_begin(void) {
    extern void k_wait_outside_begin(const char *what);
    static int holds = -1; if (holds < 0) holds = getenv("PWR_FS_READ_HOLDS") != NULL;
    const int outside = !holds && k_current();
    if (outside) k_wait_outside_begin("reading a file");
    pthread_mutex_lock(&read_lock);
    return outside;
}
static void read_end(int outside) {
    extern void k_wait_outside_end(void);
    pthread_mutex_unlock(&read_lock);
    if (outside) k_wait_outside_end();
}

static void file_handle(KThread *t, uint32_t *cmd, KObject *s) {
    (void)t; FsFile *ff = s->svc_state; uint32_t id = cmd[0] >> 16;
    switch (id) {
    case 0x802: {   /* Read(offset u64, size, buffer) -> bytes read */
        uint64_t off = cmd[1] | ((uint64_t)cmd[2] << 32); uint32_t size = cmd[3], buf = cmd[5];
        const int outside = read_begin();
        size_t n;
        if (ff->romfs && nl_romfs_layered()) {   /* rebuilt with the game mods' files (nl/layered_fs.cpp) */
            rt_mem_commit(buf, size);
            n = nl_romfs_read(off, size, g_mem + buf);
            nl_romfs_note_read(off, n);
        } else if (ff->romfs) {   /* the image inside the game file (a compressed one too: dump.c): no reads past its end */
            if (off > g_romfs_size) off = g_romfs_size;
            if (size > g_romfs_size - off) size = (uint32_t)(g_romfs_size - off);
            rt_mem_commit(buf, size);
            n = dump_read(g_dump, g_romfs_offset + off, g_mem + buf, size) ? 0 : size;
            if (n < size) nl_romfs_read_failed(off, size);   /* the log names the file and why (layered_fs.cpp) */
            nl_romfs_note_read(off, n);
        }
        if (ff->romfs) {   /* (a test) PWR_FS_READ_MBPS=<MB/s>: each RomFS read takes as long as at that speed (the
                              game's other threads go on meanwhile, as above) */
            static double mbps = -1; if (mbps < 0) { const char *e = getenv("PWR_FS_READ_MBPS"); mbps = e ? atof(e) : 0; }
            if (mbps > 0) { const double s = 0.0001 + (double)n / (mbps * 1048576.0); struct timespec ts = { (time_t)s, (long)((s - (double)(time_t)s) * 1e9) }; nanosleep(&ts, NULL); }
        }
        if (ff->romfs) {
        } else {
            fseeko(ff->f, (off_t)off, SEEK_SET);
            rt_mem_commit(buf, size);
            n = fread(g_mem + buf, 1, size, ff->f);
        }
        rt_mem_written(buf, buf + (uint32_t)n);   /* (the GPU sees what a read puts there: runtime.c) */
        read_end(outside);
        cmd[0] = HDR(0x802, 2, 2); cmd[1] = RES_OK; cmd[2] = (uint32_t)n; cmd[3] = (size << 4) | 0xC; cmd[4] = buf; return;
    }
    case 0x803: {   /* Write(offset u64, size, flush, buffer) -> bytes written */
        uint64_t off = cmd[1] | ((uint64_t)cmd[2] << 32); uint32_t size = cmd[3], buf = cmd[6];
        size_t n = 0;
        if (ff->save) recomp_saves_write_begin();   /* (save sync reads the save only between the game's writes) */
        if (!ff->romfs) { fseeko(ff->f, (off_t)off, SEEK_SET); rt_mem_commit(buf, size); n = fwrite(g_mem + buf, 1, size, ff->f); fflush(ff->f); }
        if (ff->save) recomp_saves_write_end();
        cmd[0] = HDR(0x803, 2, 2); cmd[1] = ff->romfs ? RES_UNSUPPORTED : RES_OK; cmd[2] = (uint32_t)n; cmd[3] = (size << 4) | 0xA; cmd[4] = buf; return;
    }
    case 0x804: {   /* GetSize */
        uint64_t sz = nl_romfs_layered() ? nl_romfs_size() : g_romfs_size;
        if (!ff->romfs) { off_t cur = ftello(ff->f); fseeko(ff->f, 0, SEEK_END); sz = (uint64_t)ftello(ff->f); fseeko(ff->f, cur, SEEK_SET); }
        cmd[0] = HDR(0x804, 3, 0); cmd[1] = RES_OK; cmd[2] = (uint32_t)sz; cmd[3] = (uint32_t)(sz >> 32); return;
    }
    case 0x805: {   /* SetSize */
        uint64_t sz = cmd[1] | ((uint64_t)cmd[2] << 32);
        if (ff->save) recomp_saves_write_begin();
        if (!ff->romfs) { fflush(ff->f); if (ftruncate(fileno(ff->f), (off_t)sz)) {} }
        if (ff->save) recomp_saves_write_end();
        cmd[0] = HDR(0x805, 1, 0); cmd[1] = RES_OK; return;
    }
    case 0x808: if (ff->f) fclose(ff->f); ff->f = NULL; ff->ropen = 0; cmd[0] = HDR(0x808, 1, 0); cmd[1] = RES_OK; return;   /* Close */
    case 0x809: if (ff->f) fflush(ff->f); cmd[0] = HDR(0x809, 1, 0); cmd[1] = RES_OK; return;                  /* Flush */
    case 0x80A: cmd[0] = HDR(0x80A, 1, 0); cmd[1] = RES_OK; return;                                            /* SetPriority */
    case 0x80C: {   /* OpenLinkFile -> another session of the same file (the Korean and Taiwanese games' newer SDK opens the
                       RomFS so for its streams: answered without one, the game reported a fatal error on the first map) */
        FsFile *copy = malloc(sizeof *copy); uint32_t h = 0;
        if (copy) {
            *copy = *ff;
            if (ff->f) copy->f = fopen(ff->path, ff->write ? "r+b" : "rb");
            if (ff->f && !copy->f) free(copy);
            else { KObject *o = k_alloc(KO_SESSION); o->svc = &file_service; o->svc_state = copy; h = k_new_handle(o); }
        }
        cmd[0] = HDR(0x80C, 1, 2); cmd[1] = h ? RES_OK : RES_NOT_FOUND; cmd[2] = 0x10; cmd[3] = h; return;
    }
    default:
        fprintf(stderr, "svc: unhandled fs file command %08x (replying success)\n", cmd[0]);
        cmd[0] = HDR(id, 1, 0); cmd[1] = RES_OK;
    }
}

static void dir_handle(KThread *t, uint32_t *cmd, KObject *s) {
    (void)t; FsDir *fd = s->svc_state; uint32_t id = cmd[0] >> 16;
    if (id == 0x801) {   /* Read(count, buffer) -> entries (0x228 bytes each: UTF-16 name[0x106], short name, flags, size) */
        uint32_t count = cmd[1], buf = cmd[3], n = 0; struct dirent *e;
        while (n < count && fd->d && (e = readdir(fd->d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            uint32_t ent = buf + n * 0x228; memset(g_mem + ent, 0, 0x228);
            for (int i = 0; e->d_name[i] && i < 0x105; i++) wr16(ent + 2u * (uint32_t)i, (uint8_t)e->d_name[i]);
            char p[1500]; struct stat st; snprintf(p, sizeof p, "%s/%s", fd->path, e->d_name);
            if (!stat(p, &st)) { wr8(ent + 0x21C, S_ISDIR(st.st_mode)); wr32(ent + 0x220, (uint32_t)st.st_size); }
            n++;
        }
        cmd[0] = HDR(0x801, 2, 2); cmd[1] = RES_OK; cmd[2] = n; cmd[3] = ((count * 0x228) << 4) | 0xC; cmd[4] = buf; return;
    }
    if (id == 0x802) { if (fd->d) closedir(fd->d); fd->d = NULL; cmd[0] = HDR(0x802, 1, 0); cmd[1] = RES_OK; return; }   /* Close */
    fprintf(stderr, "svc: unhandled fs directory command %08x (replying success)\n", cmd[0]);
    cmd[0] = HDR(id, 1, 0); cmd[1] = RES_OK;
}

/* ---- save states (state.h): the archives, and the open files and folders, opened again on load ---- */
#include "state.h"
const Service *fs_service_find(const char *name) {
    return !strcmp(name, file_service.name) ? &file_service : !strcmp(name, dir_service.name) ? &dir_service : NULL;
}
void fs_state_save(SBuf *b) {
    for (int i = 0; i < MAX_ARCH; i++) { Archive a; a.id = archives[i].id; path_out(archives[i].root, a.root, sizeof a.root); sb_put(b, &a, sizeof a); }
}
void fs_state_load(SRd *r) {
    sr_get(r, archives, sizeof archives);
    for (int i = 0; i < MAX_ARCH; i++) path_in(archives[i].root, sizeof archives[i].root);
}

/* the saves as bytes: each file's name under the folder (its length first), its size and itself */
static void pack_folder(SBuf *b, const char *rel, int deep) {
    char dir[1300]; snprintf(dir, sizeof dir, "%s/%s", save_root(), rel);
    DIR *d = opendir(dir); struct dirent *e;
    while (d && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char sub[700], p[2000]; struct stat st;
        if ((size_t)snprintf(sub, sizeof sub, "%s/%s", rel, e->d_name) >= sizeof sub) continue;
        snprintf(p, sizeof p, "%s/%s", save_root(), sub);
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (deep < 6) pack_folder(b, sub, deep + 1); continue; }
        if (!S_ISREG(st.st_mode) || st.st_size > (16 << 20) || b->n > (64u << 20)) continue;
        FILE *f = fopen(p, "rb"); uint8_t *data = malloc(st.st_size ? (size_t)st.st_size : 1);
        if (f && data) {
            const uint32_t size = (uint32_t)fread(data, 1, (size_t)st.st_size, f);
            sb_u32(b, (uint32_t)strlen(sub)); sb_put(b, sub, strlen(sub)); sb_u32(b, size); sb_put(b, data, size);
        }
        if (f) fclose(f);
        free(data);
    }
    if (d) closedir(d);
}
void fs_saves_pack(SBuf *b) { pack_folder(b, "savedata", 0); pack_folder(b, "extdata", 0); }
static void clear_folder(const char *dir, int deep) {   /* (the online folder's files alone) */
    DIR *d = opendir(dir); struct dirent *e;
    while (d && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[2000]; struct stat st; snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (deep < 8) { clear_folder(p, deep + 1); rmdir(p); } } else remove(p);
    }
    if (d) closedir(d);
}
void fs_online_saves(int on) {
    const char *at = getenv("PWR_SAVE_ONLINE");   /* (the saves in a folder the player chose, one a cloud service syncs: the host's not there) */
    if (!on) online_root[0] = 0;
    else if (at && *at) snprintf(online_root, sizeof online_root, "%s", at);
    else snprintf(online_root, sizeof online_root, "%s-online", own_root());
}
int fs_saves_unpack(const uint8_t *d, size_t n) {
    if (!online_root[0]) return -1;
    clear_folder(online_root, 0);
    SRd r = { d, n, 0, 0 };
    while (r.off < n) {
        char name[512]; const uint32_t len = sr_u32(&r);
        if (r.bad || !len || len >= sizeof name || r.off + len > n) return -1;
        sr_get(&r, name, len); name[len] = 0;
        const uint32_t size = sr_u32(&r);
        if (r.bad || size > n - r.off) return -1;
        for (const char *q = name; *q; q++) if (!(*q >= 'a' && *q <= 'z') && !(*q >= 'A' && *q <= 'Z') && !(*q >= '0' && *q <= '9') && !strchr("._-/ ", *q)) return -1;
        if ((strncmp(name, "savedata/", 9) && strncmp(name, "extdata/", 8)) || strstr(name, "..")) return -1;
        char p[1700]; snprintf(p, sizeof p, "%s/%s", online_root, name);
        char *slash = strrchr(p, '/'); *slash = 0; mkdirs(p); *slash = '/';
        FILE *f = fopen(p, "wb");
        const int ok = f && fwrite(d + r.off, 1, size, f) == size;
        if (f) fclose(f);
        if (!ok) return -1;
        r.off += size;
    }
    return 0;
}
int fs_session_save(KObject *o, SBuf *b) {
    if (o->svc == &file_service) {
        FsFile *ff = o->svc_state; uint32_t kind = 1, open = ff->romfs ? ff->ropen != 0 : ff->f != NULL;
        sb_u32(b, kind); sb_u32(b, (uint32_t)ff->romfs); sb_u32(b, (uint32_t)ff->write); sb_u32(b, open);
        { char p[sizeof ff->path]; path_out(ff->path, p, sizeof p); sb_put(b, p, sizeof p); }
        return 1;
    }
    if (o->svc == &dir_service) {
        FsDir *fd = o->svc_state; uint32_t kind = 2, open = fd->d != NULL;
        sb_u32(b, kind); sb_u32(b, 0); sb_u32(b, 0); sb_u32(b, open);
        { char p[sizeof fd->path]; path_out(fd->path, p, sizeof p); sb_put(b, p, sizeof p); }
        return 1;
    }
    return 0;
}
void fs_session_load(KObject *o, const char *name, SRd *r) {
    (void)name;
    uint32_t kind = sr_u32(r), romfs = sr_u32(r), write = sr_u32(r), open = sr_u32(r);
    if (kind == 1) {
        FsFile *ff = calloc(1, sizeof *ff); sr_get(r, ff->path, sizeof ff->path); path_in(ff->path, sizeof ff->path);
        ff->romfs = (int)romfs; ff->write = (int)write;
        if (romfs) ff->ropen = (int)open;   /* it reads through g_dump */
        else if (open && ff->path[0]) ff->f = fopen(ff->path, write ? "r+b" : "rb");
        if (open && (romfs ? !g_dump : !ff->f)) fprintf(stderr, "state: %s could not be opened again\n", romfs ? "the RomFS" : ff->path);
        o->svc = &file_service; o->svc_state = ff;
    } else if (kind == 2) {
        FsDir *fd = calloc(1, sizeof *fd); sr_get(r, fd->path, sizeof fd->path); path_in(fd->path, sizeof fd->path);
        if (open) fd->d = opendir(fd->path);
        o->svc = &dir_service; o->svc_state = fd;
    }
}
