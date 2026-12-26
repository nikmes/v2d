#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_batch.h"
#include "v2d_draw.h"
#include "v2d_font.h"
#include "v2d_shader.h"
#include "v2d_text.h"
#include "v2d_vertex.h"

extern void *__real_malloc(size_t size);
extern void *__real_calloc(size_t n, size_t size);
extern void *__real_realloc(void *p, size_t size);
extern void __real_free(void *p);
static int s_counting;
static int s_calls;

void *__wrap_malloc(size_t size)
{
    if (s_counting) s_calls++;
    return __real_malloc(size);
}
void *__wrap_calloc(size_t n, size_t size)
{
    if (s_counting) s_calls++;
    return __real_calloc(n, size);
}
void *__wrap_realloc(void *p, size_t size)
{
    if (s_counting) s_calls++;
    return __real_realloc(p, size);
}
void __wrap_free(void *p)
{
    if (s_counting) s_calls++;
    __real_free(p);
}

void TraceLog(int logLevel, const char *text, ...)
{
    (void)logLevel;
    (void)text;
}
unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    (void)fileName;
    if (dataSize) *dataSize = 0;
    return NULL;
}
void UnloadFileData(unsigned char *data)
{
    (void)data;
}
Font GetFontDefault(void)
{
    Font f;
    memset(&f, 0, sizeof(f));
    return f;
}
int GetFPS(void)
{
    return 0;
}

int v2d__shader_backend_create(int slot, const char *vs, unsigned int vs_len, const char *fs,
                               unsigned int fs_len)
{
    (void)slot; (void)vs; (void)vs_len;
    return (fs && fs_len > 0u) ? 0 : -1;
}
void v2d__shader_backend_destroy(int slot) { (void)slot; }
int v2d__shader_backend_uniform_info(int slot, const char *name, V2dShaderUniformInfo *info)
{
    (void)slot;
    if (!name || !info) return -1;
    memset(info, 0, sizeof(*info));
    if (strcmp(name, "uTint") == 0) {
        info->components = 4;
        info->array_size = 1;
        info->stage_mask = 2;
        return 0;
    }
    return -1;
}
int v2d__shader_backend_bind_uniform(int slot, int loc, const char *name)
{
    (void)slot; (void)loc; (void)name;
    return 0;
}

static int s_failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static uint8_t s_vmem[256 * 1024];
static uint8_t s_cmem[8192];
static uint8_t s_umem[8192];
static V2dBatch s_batch;
static V2dGlyph s_glyphs[2];
static uint32_t s_pages[1] = { 1u };
static V2dFontData s_font;

static void setup_font(void)
{
    memset(&s_font, 0, sizeof(s_font));
    memset(s_glyphs, 0, sizeof(s_glyphs));
    for (int i = 0; i < 2; i++) {
        s_glyphs[i].value = 'A' + i;
        s_glyphs[i].advance = 8;
        s_glyphs[i].offset_x = 0;
        s_glyphs[i].offset_y = 0;
        s_glyphs[i].width = 6;
        s_glyphs[i].height = 8;
        s_glyphs[i].page = 0;
        s_glyphs[i].x = 4 + i * 10;
        s_glyphs[i].y = 4;
        s_glyphs[i].has_bitmap = 1;
    }
    s_font.base_size = 10;
    s_font.padding = 4;
    s_font.page_size = 1024;
    s_font.page_count = 1;
    s_font.glyph_count = 2;
    s_font.glyphs = s_glyphs;
    s_font.page_handles = s_pages;
}

int main(void)
{
    setup_font();
    Texture2D tex = { 0 };
    tex.id = 0x10001u;
    tex.width = 32;
    tex.height = 32;
    Texture2D tex2 = { 0 };
    tex2.id = 0x10002u;
    tex2.width = 32;
    tex2.height = 32;
    V2dSprite sprites[8];
    for (int i = 0; i < 8; i++) {
        sprites[i].source = (Rectangle){ 0, 0, 32, 32 };
        sprites[i].position = (Vector2){ 100.0f + i * 20.0f, 100.0f };
        sprites[i].rotation = i * 15.0f;
        sprites[i].scale = 1.0f;
        sprites[i].tint = (Color){ 255, 200, 100, 255 };
    }

    Shader shader = LoadShaderFromMemory(NULL, "half4 main() : COLOR { return half4(1,1,1,1); }");
    CHECK(IsShaderValid(shader));
    int tint_loc = GetShaderLocation(shader, "uTint");
    CHECK(tint_loc == 0);
    float tint[4] = { 1.0f, 0.5f, 0.25f, 1.0f };
    Texture2D shapes = GetShapesTexture();
    (void)shapes;

    s_calls = 0;
    s_counting = 1;
    for (int f = 0; f < 4; f++) {
        v2d_batch_clear_camera(&s_batch);
        v2d_batch_init(&s_batch, s_vmem, sizeof(s_vmem), s_cmem, sizeof(s_cmem), 960, 544);
        v2d_batch_set_uniform_ring(&s_batch, s_umem, sizeof(s_umem));
        v2d__draw_set_batch(&s_batch);
        v2d_batch_clear(&s_batch, 0.1f, 0.1f, 0.1f, 1.0f);
        DrawRectangle(10, 10, 100, 50, RED);
        DrawLineEx((Vector2){ 0, 0 }, (Vector2){ 100, 100 }, 3.0f, GREEN);
        DrawCircleV((Vector2){ 200, 200 }, 20.0f, BLUE);
        DrawTriangle((Vector2){ 0, 0 }, (Vector2){ 40, 0 }, (Vector2){ 0, 40 }, YELLOW);
        DrawRectangleRounded((Rectangle){ 50, 50, 120, 80 }, 0.4f, 8, WHITE);
        v2d_draw_sprites(tex, sprites, 8);
        V2dEffectParams fx = { 0.75f, 1.0f };
        v2d_effect_draw(tex, (Rectangle){ 0, 0, 32, 32 }, (Rectangle){ 0, 0, 64, 64 },
                        V2D_EFFECT_CRT, &fx);
        V2dTransitionParams tp = { 0.5f, 1.0f };
        v2d_transition_draw(tex, tex2, (Rectangle){ 0, 0, 32, 32 },
                            (Rectangle){ 0, 0, 64, 64 }, V2D_TRANSITION_FADE, &tp);
        V2dGradeParams gp = { 1.1f, 1.0f, 0.8f };
        v2d_grade_draw(tex, (Rectangle){ 0, 0, 32, 32 }, (Rectangle){ 0, 0, 64, 64 }, &gp);
        v2d_text_draw_data(&s_font, "AB", 10.0f, 10.0f, 16.0f, 1.0f, WHITE, V2D_BLEND_ALPHA);
        BeginShaderMode(shader);
        SetShaderValue(shader, tint_loc, tint, SHADER_UNIFORM_VEC4);
        DrawTexturePro(tex, (Rectangle){ 0, 0, 32, 32 }, (Rectangle){ 20, 20, 64, 64 },
                       (Vector2){ 0, 0 }, 0.0f, WHITE);
        DrawRectangle(100, 100, 30, 20, RED);
        v2d_text_draw_data(&s_font, "AB", 40.0f, 40.0f, 16.0f, 1.0f, WHITE, V2D_BLEND_ALPHA);
        EndShaderMode();
        v2d_batch_set_scissor(&s_batch, 10, 10, 200, 200);
        v2d_batch_clear_scissor(&s_batch);
        v2d_flush();
        CHECK(v2d_batch_error(&s_batch) == 0);
    }
    s_counting = 0;
    CHECK(s_calls == 0);
    UnloadShader(shader);
    v2d__draw_set_batch(NULL);
    if (s_failures) {
        fprintf(stderr, "test_frame_alloc: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_frame_alloc: ok (0 allocator calls in 4 recorded frames)\n");
    return 0;
}
