/* pica_fsgen.c: pica.frag compiled for one material's setup (phones) */
#pragma once
#include <stdint.h>
#include <vulkan/vulkan.h>

#define FSGEN_NSC 38   /* pica.frag's constants (pica_vk.c PKey sc) */
int pica_fsgen_usable(void);   /* libshaderc is there */
/* The module for the setup sc (nd: without the depth write), made now if it is new (about 10 ms); VK_NULL_HANDLE when it
   could not be. Any thread. */
VkShaderModule pica_fsgen_module(VkDevice dev, int nd, const uint32_t sc[FSGEN_NSC]);
int pica_fsgen_count(void);    /* the setups made so far */
