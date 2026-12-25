#ifndef V2D_BATCH_H
#define V2D_BATCH_H

#include <stdint.h>

#include "v2d_ring.h"
#include "v2d_vertex.h"

#define V2D_BATCH_MAX_QUADS 16000u
#define V2D_DRAWCMD_SIZE 32u

typedef enum V2dProgramKind {
    V2D_PROG_SOLID = 0,
    V2D_PROG_CLEAR = 1,
    V2D_PROG_COUNT = 2
} V2dProgramKind;

typedef enum V2dBlendMode {
    V2D_BLEND_NONE = 0,
    V2D_BLEND_NORMAL = 1,
    V2D_BLEND_COUNT = 2
} V2dBlendMode;

typedef enum V2dCmdKind {
    V2D_CMD_RUN = 0,
    V2D_CMD_CLEAR = 1
} V2dCmdKind;

typedef struct V2dDrawCmd {
    uint8_t kind;
    uint8_t program;
    uint8_t blend;
    uint8_t reserved;
    uint32_t first_vertex;
    uint32_t vertex_count;
    uint32_t quad_count;
    float clear_color[4];
} V2dDrawCmd;

typedef struct V2dBatch {
    V2dRing vertex_ring;
    V2dRing cmd_ring;
    int width;
    int height;
    uint8_t program;
    uint8_t blend;
    uint8_t run_open;
    uint32_t run_first_vertex;
    uint32_t run_quads;
    int error;
} V2dBatch;

void v2d_batch_init(V2dBatch *b, void *vertex_mem, uint32_t vertex_bytes,
                    void *cmd_mem, uint32_t cmd_bytes, int width, int height);
void v2d_batch_reset(V2dBatch *b);
void v2d_batch_set_state(V2dBatch *b, uint8_t program, uint8_t blend);
int v2d_batch_add_quad(V2dBatch *b, float x, float y, float w, float h, uint32_t rgba);
void v2d_batch_flush(V2dBatch *b);
void v2d_batch_clear(V2dBatch *b, float r, float g, float b_comp, float a);
uint32_t v2d_batch_command_count(const V2dBatch *b);
const V2dDrawCmd *v2d_batch_commands(const V2dBatch *b);
int v2d_batch_error(const V2dBatch *b);

#endif /* V2D_BATCH_H */
