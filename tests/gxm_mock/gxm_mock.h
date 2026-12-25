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

#endif /* V2D_GXM_MOCK_API_H */
