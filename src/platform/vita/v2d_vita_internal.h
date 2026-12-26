#ifndef V2D_VITA_INTERNAL_H
#define V2D_VITA_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#include <psp2/gxm.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/types.h>

#define V2D_SCREEN_WIDTH 960
#define V2D_SCREEN_HEIGHT 544
#define V2D_SCREEN_STRIDE 1024

#ifndef V2D_TITLE_ID
#define V2D_TITLE_ID "VITD00001"
#endif
#define V2D_DATA_DIR "ux0:data/" V2D_TITLE_ID
#define V2D_SHADER_DIR V2D_DATA_DIR "/shaders"
#define V2D_LOG_PATH V2D_DATA_DIR "/log.txt"
#define V2D_RT_SCENES_PER_FRAME 2u

/* Logging */
void v2d__log_init(void);
void v2d__log_close(void);
void v2d__log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Platform file root */
void v2d__ensure_data_dir(void);

/* GXM memory helpers (v2d_vita_gxm.c) */
void *v2d__gpu_alloc(const char *name, SceKernelMemBlockType type, unsigned int size,
                     SceUID *uid, int map_rw);
void v2d__gpu_free(SceUID uid, void *base);
void v2d__gpu_free_deferred(SceUID uid, void *base);
void *v2d__gpu_pool_alloc(uint32_t size, uint32_t align, int *pool_out);
void v2d__gpu_pool_free(int pool, void *ptr);
void v2d__gpu_pool_free_deferred(int pool, void *ptr, uint32_t slot);
int v2d__gpu_pool_sync(int pool, void *ptr, uint32_t size);
void *v2d__usse_alloc(const char *name, unsigned int size, int fragment, SceUID *uid,
                      unsigned int *offset);
void v2d__usse_free(SceUID uid, void *base, int fragment);

struct V2dGfxStats;

/* GXM device and frame loop (v2d_vita_gxm.c) */
int v2d__gxm_init(void);
void v2d__gxm_shutdown(void);
void v2d__gxm_set_vblank_interval(int vblanks);
int v2d__gxm_begin(void);
int v2d__gxm_end(void);
int v2d__gxm_is_initialized(void);
int v2d__gxm_begin_texture_mode(uint32_t handle);
int v2d__gxm_end_texture_mode(void);
int v2d__gxm_in_texture_mode(void);
int v2d__gxm_in_frame(void);
void v2d__gxm_rt_destroy_deferred(uint32_t slot);
SceGxmContext *v2d__gxm_context(void);
SceGxmShaderPatcher *v2d__gxm_patcher(void);
unsigned int v2d__gxm_frame_count(void);
void v2d__gxm_render_size(int *w, int *h);
void v2d__gxm_stats_snapshot(struct V2dGfxStats *out);
void v2d__gxm_pool_usage(uint32_t *cdram_used, uint32_t *cdram_peak, uint32_t *cdram_total,
                         uint32_t *main_used, uint32_t *main_peak, uint32_t *main_total);
int v2d__gxm_read_screen_rgba(unsigned char *dst, int dst_stride, int *out_w, int *out_h);

/* Shader blob provider (v2d_vita_shader.c) */
int v2d__shaders_init(void);
void v2d__shaders_shutdown(void);
const unsigned char *v2d__shader_blob(const char *name, unsigned int *size);
uint32_t v2d__gxm_prog_tag(void);

/* Input platform layer (v2d_vita_input.c) */
int v2d__vita_input_init(void);
void v2d__vita_input_shutdown(void);
void v2d__vita_input_poll(void);

/* Text / font helpers (v2d_vita_text.c) */
int v2d__text_init(void);
void v2d__text_shutdown(void);

/* A8 texture upload (v2d_vita_texture.c); format_variant 1 = A8, 2 = alternate A8 */
uint32_t v2d__vita_texture_create_a8(const uint8_t *pixels, int w, int h, int point_filter,
                                     int format_variant);
void v2d__vita_texture_unload(uint32_t handle);

/* Recorded frame drawing (v2d_vita_gxm.c) */
int v2d__gxm_record_clear(float red, float green, float blue, float alpha);
void v2d__gxm_flush(void);

#endif /* V2D_VITA_INTERNAL_H */
