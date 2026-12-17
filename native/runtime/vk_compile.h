/* Calls into the GPU driver's shader compiler (vkCreateGraphicsPipelines, vkCreateShaderModule), made one at a time where
 * the driver needs it: Huawei's Maleoon GPUs (3DNewLand #14: a Maleoon 910's compiler, libbishenggpucompiler_v200.so,
 * crashed with a SIGSEGV on a pipeline compile thread at the title of the first start, while the renderer's three
 * threads compiled together). video.c decides from the device (PWR_VK_SERIAL_COMPILE=0|1 chooses); pica_vk.c then
 * compiles on one thread. Not yet tried on such a GPU. */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

extern int g_vk_huawei;           /* video.c: the device is Huawei's own GPU (Maleoon), with Huawei's driver */
extern int g_vk_serial_compile;   /* video.c: the compiler's calls are made one at a time */
void vk_compile_lock(void);       /* around each call into the compiler (nothing when g_vk_serial_compile is 0) */
void vk_compile_unlock(void);

#ifdef __cplusplus
}
#endif
