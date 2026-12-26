#ifndef V2D_BATCH_H
#define V2D_BATCH_H

#include <stdint.h>

#include "v2d_camera.h"
#include "v2d_ring.h"
#include "v2d_vertex.h"

#define V2D_BATCH_MAX_QUADS 8192u
#define V2D_DRAWCMD_SIZE 32u

typedef enum V2dProgramKind {
    V2D_PROG_SOLID = 0,
    V2D_PROG_CLEAR = 1,
    V2D_PROG_RGBA = 2,
    V2D_PROG_MASK = 3,
    V2D_PROG_EFFECT = 4,
    V2D_PROG_TRANSITION = 5,
    V2D_PROG_GRADE = 6,
    V2D_PROG_CUSTOM = 7,
    V2D_PROG_COUNT = 8
} V2dProgramKind;

typedef enum V2dBlendMode {
    V2D_BLEND_NONE = 0,
    V2D_BLEND_ALPHA = 1,
    V2D_BLEND_ADDITIVE = 2,
    V2D_BLEND_MULTIPLIED = 3,
    V2D_BLEND_ADD_COLORS = 4,
    V2D_BLEND_SUBTRACT_COLORS = 5,
    V2D_BLEND_COUNT = 6
} V2dBlendMode;

#define V2D_BLEND_NORMAL V2D_BLEND_ALPHA

typedef enum V2dCmdKind {
    V2D_CMD_RUN = 0,
    V2D_CMD_CLEAR = 1,
    V2D_CMD_SCISSOR_SET = 2,
    V2D_CMD_SCISSOR_OFF = 3
} V2dCmdKind;

typedef struct V2dBatchVert {
    float x;
    float y;
    float u;
    float v;
    uint32_t rgba;
} V2dBatchVert;

typedef struct V2dDrawCmd {
    uint8_t kind;
    uint8_t program;
    uint8_t blend;
    uint8_t reserved;
    uint32_t first_vertex;
    uint32_t vertex_count;
    uint32_t quad_count;
    union {
        float clear_color[4];
        int32_t scissor[4];
        struct {
            uint32_t texture;
            uint32_t effect;
            float strength;
            float time;
        } run;
        struct {
            uint32_t texture;
            uint32_t texture2;
            float progress;
            float time;
        } trans;
        struct {
            uint32_t texture;
            float brightness;
            float contrast;
            float saturation;
        } grade;
        struct {
            uint32_t texture;
            uint32_t texture2;
            uint32_t uniform_offset;
            uint32_t uniform_count;
        } custom;
    } u;
} V2dDrawCmd;

typedef struct V2dBatch {
    V2dRing vertex_ring;
    V2dRing cmd_ring;
    V2dRing uniform_ring;
    int width;
    int height;
    uint8_t program;
    uint8_t blend;
    uint32_t texture;
    uint32_t texture2;
    uint32_t effect;
    float effect_strength;
    float effect_time;
    uint32_t transition;
    float transition_progress;
    float transition_time;
    float grade_brightness;
    float grade_contrast;
    float grade_saturation;
    uint8_t custom_slot;
    uint8_t run_open;
    uint32_t run_first_vertex;
    uint32_t run_quads;
    int error;
    V2dCamera camera;
    float cam_c;
    float cam_s;
    int scissor_active;
    int scissor_x;
    int scissor_y;
    int scissor_w;
    int scissor_h;
} V2dBatch;

void v2d_batch_init(V2dBatch *b, void *vertex_mem, uint32_t vertex_bytes,
                    void *cmd_mem, uint32_t cmd_bytes, int width, int height);
void v2d_batch_reset(V2dBatch *b);
void v2d_batch_new_scene(V2dBatch *b, int width, int height);
void v2d_batch_set_state(V2dBatch *b, uint8_t program, uint8_t blend);
void v2d_batch_set_texture(V2dBatch *b, uint32_t texture);
void v2d_batch_set_texture2(V2dBatch *b, uint32_t texture2);
void v2d_batch_set_effect(V2dBatch *b, uint32_t effect, float strength, float time);
void v2d_batch_set_transition(V2dBatch *b, uint32_t transition, float progress, float time);
void v2d_batch_set_grade(V2dBatch *b, float brightness, float contrast, float saturation);
void v2d_batch_set_custom(V2dBatch *b, uint8_t slot, uint32_t texture, uint32_t texture2);
void v2d_batch_set_uniform_ring(V2dBatch *b, void *mem, uint32_t bytes);
int v2d_batch_add_quad(V2dBatch *b, float x, float y, float w, float h, uint32_t rgba);
int v2d_batch_add_quad_verts(V2dBatch *b, const V2dBatchVert v[4]);
int v2d_batch_add_triangle_verts(V2dBatch *b, const V2dBatchVert v[3]);
int v2d_batch_add_quad_fast(V2dBatch *b, float x0, float y0, float x1, float y1,
                            float x2, float y2, float x3, float y3,
                            float u0, float v0, float u1, float v1, uint32_t rgba);
int v2d_batch_add_tri_solid(V2dBatch *b, float x0, float y0, float x1, float y1,
                            float x2, float y2, uint32_t rgba);
int v2d_batch_add_tri_color(V2dBatch *b, float x0, float y0, float x1, float y1,
                            float x2, float y2, uint32_t color);
uint32_t v2d_batch_color_word(uint32_t rgba);
void v2d_batch_set_camera(V2dBatch *b, float offset_x, float offset_y,
                          float target_x, float target_y, float rotation_deg, float zoom);
void v2d_batch_clear_camera(V2dBatch *b);
void v2d_batch_set_scissor(V2dBatch *b, int x, int y, int w, int h);
void v2d_batch_clear_scissor(V2dBatch *b);
void v2d_batch_flush(V2dBatch *b);
void v2d_batch_clear(V2dBatch *b, float r, float g, float b_comp, float a);
uint32_t v2d_batch_command_count(const V2dBatch *b);
const V2dDrawCmd *v2d_batch_commands(const V2dBatch *b);
int v2d_batch_error(const V2dBatch *b);
void v2d_batch_build_quad_ib(uint16_t *indices, uint32_t quad_count);

#endif /* V2D_BATCH_H */
