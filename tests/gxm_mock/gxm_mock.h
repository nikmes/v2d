#ifndef V2D_GXM_MOCK_API_H
#define V2D_GXM_MOCK_API_H

#include <stdint.h>

void gxm_mock_reset(void);
void gxm_mock_register_buffer(const void *ptr, uint32_t size);
int gxm_mock_error_count(void);
const char *gxm_mock_last_error(void);

int gxm_mock_draw_count(void);
int gxm_mock_draw_info(int index, uint32_t *index_count, const void **index_data,
                       const void **stream);
int gxm_mock_vp_set_calls(void);
int gxm_mock_fp_set_calls(void);
int gxm_mock_stream_set_calls(void);
int gxm_mock_viewport_calls(void);
int gxm_mock_uniform_reserve_calls(void);
int gxm_mock_fragment_programs_with_blend(void);
int gxm_mock_fragment_programs_without_blend(void);

int gxm_mock_vp_count(void);
int gxm_mock_vp_attr_count(int vp);
int gxm_mock_vp_stride(int vp);
int gxm_mock_vp_attr(int vp, int index, uint16_t *offset, uint8_t *format, uint8_t *components);

int gxm_mock_last_screen_uniform(float out[4]);
int gxm_mock_last_clear_uniform(float out[4]);
int gxm_mock_last_effect_uniform(float out[4]);
int gxm_mock_last_tex_size_uniform(float out[4]);
int gxm_mock_last_transition_uniform(float out[4]);
int gxm_mock_last_grade_uniform(float out[4]);
int gxm_mock_custom_uniform(const char *name, float out[16], unsigned int *count);
int gxm_mock_unregister_count(void);
int gxm_mock_fp_release_count(void);
int gxm_mock_vp_release_count(void);

int gxm_mock_stencil_event_count(void);
int gxm_mock_stencil_event(int index, int *func, int *sfail, int *dfail, int *dpass);
int gxm_mock_stencil_event_ref(int index);
int gxm_mock_stencil_ref_calls(void);
int gxm_mock_texture_swizzled_count(void);
int gxm_mock_texture_linear_count(void);
unsigned gxm_mock_last_texture_format(void);
int gxm_mock_texture_bind_calls(void);
int gxm_mock_texture2_bind_calls(void);
int gxm_mock_texture_validate_calls(void);
int gxm_mock_texture_min_filter(void);
int gxm_mock_texture_mag_filter(void);
int gxm_mock_texture_mip_filter(void);
int gxm_mock_texture_u_addr(void);
int gxm_mock_texture_v_addr(void);
int gxm_mock_texture_mip_count(void);
int gxm_mock_cull_calls(void);
int gxm_mock_depth_write_calls(void);
int gxm_mock_depth_func_calls(void);
unsigned int gxm_mock_stencil_ref_value(void);

int gxm_mock_fp_count(void);
const void *gxm_mock_current_fp(void);
int gxm_mock_fp_blend(const void *fp, int *colorMask, int *colorFunc, int *alphaFunc,
                      int *colorSrc, int *colorDst, int *alphaSrc, int *alphaDst);
int gxm_mock_rt_create_calls(void);
int gxm_mock_rt_destroy_calls(void);
unsigned gxm_mock_rt_width(void);
unsigned gxm_mock_rt_height(void);
unsigned gxm_mock_rt_scenes(void);
unsigned gxm_mock_color_width(void);
unsigned gxm_mock_color_height(void);
unsigned gxm_mock_color_stride(void);
unsigned gxm_mock_depth_stride(void);
float gxm_mock_depth_bg_depth(void);
int gxm_mock_depth_bg_stencil(void);
int gxm_mock_scene_begins(void);
int gxm_mock_scene_ends(void);
const void *gxm_mock_scene_target(int index);
int gxm_mock_scene_has_depth(int index);

#endif /* V2D_GXM_MOCK_API_H */
