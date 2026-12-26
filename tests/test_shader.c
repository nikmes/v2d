#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_batch.h"
#include "v2d_draw.h"
#include "v2d_shader.h"
#include "v2d_vertex.h"

static int s_failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static int s_logs;
static char s_last_log[256];

void TraceLog(int logLevel, const char *text, ...)
{
    (void)logLevel;
    va_list ap;
    va_start(ap, text);
    s_logs++;
    if (text) vsnprintf(s_last_log, sizeof(s_last_log), text, ap);
    va_end(ap);
}

static int s_create_calls;
static int s_destroy_calls;
static int s_bind_calls;
static unsigned int s_last_vs_len;
static unsigned int s_last_fs_len;

int v2d__shader_backend_create(int slot, const char *vs, unsigned int vs_len, const char *fs,
                               unsigned int fs_len)
{
    if (slot < 0 || slot >= 16 || !fs || fs_len == 0u) return -1;
    if (strstr(fs, "BAD")) return -1;
    s_create_calls++;
    s_last_vs_len = vs ? vs_len : 0u;
    s_last_fs_len = fs_len;
    return 0;
}

void v2d__shader_backend_destroy(int slot)
{
    if (slot < 0 || slot >= 16) return;
    s_destroy_calls++;
}

int v2d__shader_backend_uniform_info(int slot, const char *name, V2dShaderUniformInfo *info)
{
    (void)slot;
    if (!name || !info) return -1;
    memset(info, 0, sizeof(*info));
    info->components = 1;
    info->array_size = 1;
    info->stage_mask = 2;
    if (strcmp(name, "texture0") == 0 || strcmp(name, "uTex") == 0) {
        info->is_sampler = 1;
        info->sampler_unit = 0;
        info->components = 1;
        return 0;
    }
    if (strcmp(name, "uTex2") == 0 || strcmp(name, "texture1") == 0) {
        info->is_sampler = 1;
        info->sampler_unit = 1;
        info->components = 1;
        return 0;
    }
    if (strcmp(name, "uTint") == 0) {
        info->components = 4;
        return 0;
    }
    if (strcmp(name, "uTime") == 0) return 0;
    if (strcmp(name, "uWeights") == 0) {
        info->array_size = 2;
        return 0;
    }
    if (strcmp(name, "uMode") == 0) return 0;
    if (strcmp(name, "uMat") == 0) {
        info->components = 4;
        info->array_size = 4;
        return 0;
    }
    if (strcmp(name, "uOffset") == 0) {
        info->components = 4;
        info->stage_mask = 1;
        return 0;
    }
    if (strcmp(name, "uBig") == 0) {
        info->components = 4;
        info->array_size = 8;
        return 0;
    }
    if (strncmp(name, "uN", 2) == 0) return 0;
    return -1;
}

int v2d__shader_backend_bind_uniform(int slot, int loc, const char *name)
{
    (void)slot;
    (void)loc;
    (void)name;
    s_bind_calls++;
    return 0;
}

static unsigned char *fake_file_load(const char *fileName, int *dataSize)
{
    const char *src = NULL;
    if (strcmp(fileName, "valid_fs.cg") == 0) src = "half4 main() : COLOR { return half4(1,1,1,1); }";
    else if (strcmp(fileName, "valid_vs.cg") == 0) src = "void main() { }";
    else if (strcmp(fileName, "bad_fs.cg") == 0) src = "BAD";
    if (!src) return NULL;
    size_t n = strlen(src);
    unsigned char *out = (unsigned char *)malloc(n + 1u);
    if (!out) return NULL;
    memcpy(out, src, n + 1u);
    if (dataSize) *dataSize = (int)n;
    return out;
}

unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    return fake_file_load(fileName, dataSize);
}

void UnloadFileData(unsigned char *data)
{
    free(data);
}

static uint8_t s_vmem[256 * 1024];
static uint8_t s_cmem[16 * 1024];
static uint8_t s_umem[16 * 1024];
static V2dBatch s_batch;

static const Texture2D k_tex = { 0x10001u, 64, 32, 0, 0 };
static const Texture2D k_tex2 = { 0x10002u, 64, 32, 0, 0 };
static const Rectangle k_src = { 0, 0, 64, 32 };
static const Rectangle k_dst = { 10, 20, 64, 32 };

static void reset_batch(void)
{
    v2d_batch_init(&s_batch, s_vmem, sizeof(s_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    v2d_batch_set_uniform_ring(&s_batch, s_umem, sizeof(s_umem));
    v2d__draw_set_batch(&s_batch);
    v2d__draw_set_blend(V2D_BLEND_ALPHA);
    EndShaderMode();
}

static Shader load_basic_raw(void)
{
    return LoadShaderFromMemory(NULL, "half4 main() : COLOR { return half4(1,1,1,1); }");
}

static Shader load_basic(void)
{
    Shader s = load_basic_raw();
    CHECK(IsShaderValid(s));
    return s;
}

static void test_invalid_and_defaults(void)
{
    Shader bad;
    memset(&bad, 0, sizeof(bad));
    CHECK(!IsShaderValid(bad));
    CHECK(GetShaderLocation(bad, "uTint") == -1);
    CHECK(GetShaderLocationAttrib(bad, "aPos") == -1);
    s_logs = 0;
    BeginShaderMode(bad);
    BeginShaderMode(bad);
    CHECK(s_logs == 1);
    EndShaderMode();
    UnloadShader(bad);

    CHECK(!IsShaderValid(LoadShaderFromMemory(NULL, NULL)));
    CHECK(!IsShaderValid(LoadShaderFromMemory(NULL, "")));
    CHECK(!IsShaderValid(LoadShaderFromMemory(NULL, "HALF4 BAD")));
    CHECK(!IsShaderValid(LoadShader(NULL, NULL)));
    CHECK(!IsShaderValid(LoadShader(NULL, "missing.cg")));
    CHECK(!IsShaderValid(LoadShader("valid_vs.cg", "bad_fs.cg")));
    CHECK(!IsShaderValid(LoadShader("missing_vs.cg", "valid_fs.cg")));
}

static void test_load_variants_and_limits(void)
{
    reset_batch();
    int creates0 = s_create_calls;
    Shader s = load_basic();
    CHECK(s_create_calls == creates0 + 1 && s_last_vs_len == 0u && s_last_fs_len > 0u);
    CHECK(s.id != 0u && s.locs != NULL);
    for (int i = 0; i < RL_MAX_SHADER_LOCATIONS; i++) CHECK(s.locs[i] == -1);

    Shader sv = LoadShaderFromMemory("void main() { }", "half4 main() : COLOR { return half4(0,0,0,1); }");
    CHECK(IsShaderValid(sv));
    CHECK(s_last_vs_len > 0u);

    Shader f1 = LoadShader(NULL, "valid_fs.cg");
    CHECK(IsShaderValid(f1));
    Shader f2 = LoadShader("valid_vs.cg", "valid_fs.cg");
    CHECK(IsShaderValid(f2));
    CHECK(s_last_vs_len > 0u);
    UnloadShader(f1);
    UnloadShader(f2);
    UnloadShader(sv);
    UnloadShader(s);

    Shader live[16];
    for (int i = 0; i < 16; i++) {
        live[i] = load_basic();
        CHECK(IsShaderValid(live[i]));
    }
    Shader over = load_basic_raw();
    CHECK(!IsShaderValid(over));
    UnloadShader(live[3]);
    CHECK(!IsShaderValid(live[3]));
    Shader again = load_basic();
    CHECK(IsShaderValid(again) && again.id != live[3].id);
    for (int i = 0; i < 16; i++) {
        if (i != 3) UnloadShader(live[i]);
    }
    UnloadShader(again);
    UnloadShader(live[3]);
    CHECK(s_destroy_calls == s_create_calls);
}

static void test_locations_and_uniforms(void)
{
    reset_batch();
    Shader s = load_basic();
    CHECK(GetShaderLocation(s, NULL) == -1);
    CHECK(GetShaderLocation(s, "unknown") == -1);
    CHECK(GetShaderLocation(s, "uBig") == -1);
    int tint = GetShaderLocation(s, "uTint");
    CHECK(tint == 0);
    CHECK(GetShaderLocation(s, "uTint") == 0);
    CHECK(s.locs[tint] == tint);
    int time = GetShaderLocation(s, "uTime");
    int wei = GetShaderLocation(s, "uWeights");
    int mode = GetShaderLocation(s, "uMode");
    int mat = GetShaderLocation(s, "uMat");
    int prim = GetShaderLocation(s, "texture0");
    int sec = GetShaderLocation(s, "uTex2");
    CHECK(time == 1 && wei == 2 && mode == 3 && mat == 4 && prim == 5 && sec == 6);

    CHECK(GetShaderLocationAttrib(s, "aPos") == SHADER_LOC_VERTEX_POSITION);
    CHECK(GetShaderLocationAttrib(s, "aUV") == SHADER_LOC_VERTEX_TEXCOORD01);
    CHECK(GetShaderLocationAttrib(s, "aColor") == SHADER_LOC_VERTEX_COLOR);
    CHECK(GetShaderLocationAttrib(s, "aNorm") == -1);
    CHECK(GetShaderLocationAttrib(s, NULL) == -1);

    float tint_v[4] = { 0.25f, 0.5f, 0.75f, 1.0f };
    float time_v = 2.5f;
    float weights[2] = { 0.125f, 0.875f };
    int mode_v = 7;
    Matrix m;
    for (int i = 0; i < 16; i++) (&m.m0)[i] = (float)(i + 1);

    reset_batch();
    BeginShaderMode(s);
    SetShaderValue(s, tint, tint_v, SHADER_UNIFORM_VEC4);
    SetShaderValue(s, time, &time_v, SHADER_UNIFORM_FLOAT);
    SetShaderValueV(s, wei, weights, SHADER_UNIFORM_FLOAT, 2);
    SetShaderValue(s, mode, &mode_v, SHADER_UNIFORM_INT);
    SetShaderValueMatrix(s, mat, m);
    SetShaderValueTexture(s, sec, k_tex2);
    DrawTexturePro(k_tex, k_src, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    EndShaderMode();
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    const V2dDrawCmd *cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].program == V2D_PROG_CUSTOM);
    CHECK(cmd[0].blend == V2D_BLEND_NORMAL);
    CHECK(cmd[0].u.custom.texture == k_tex.id);
    CHECK(cmd[0].u.custom.texture2 == k_tex2.id);
    CHECK(cmd[0].u.custom.uniform_count == 32u);
    const float *u = (const float *)s_umem + cmd[0].u.custom.uniform_offset;
    /* 0..3 tint, 4 time + pad, 8..9 weights + pad, 12 mode(int bits) + pad,
     * 16..31 matrix; samplers skipped. */
    CHECK(u[0] == 0.25f && u[1] == 0.5f && u[2] == 0.75f && u[3] == 1.0f);
    CHECK(u[4] == 2.5f && u[5] == 0.0f && u[6] == 0.0f && u[7] == 0.0f);
    CHECK(u[8] == 0.125f && u[9] == 0.875f && u[10] == 0.0f && u[11] == 0.0f);
    CHECK(u[12] == 7.0f && u[13] == 0.0f && u[14] == 0.0f && u[15] == 0.0f);
    for (int i = 0; i < 16; i++) CHECK(u[16 + i] == (float)(i + 1));

    /* Type/count mismatches are ignored; each warning condition logs once. */
    float wrong[4] = { 9, 9, 9, 9 };
    s_logs = 0;
    SetShaderValue(s, tint, wrong, SHADER_UNIFORM_VEC2);
    SetShaderValueV(s, wei, wrong, SHADER_UNIFORM_FLOAT, 3);
    SetShaderValue(s, prim, &wrong, SHADER_UNIFORM_SAMPLER2D);
    SetShaderValueMatrix(s, tint, m);
    SetShaderValueTexture(s, tint, k_tex2);
    SetShaderValueTexture(s, prim, k_tex2);
    CHECK(s_logs == 2);
    s_logs = 0;
    SetShaderValue(s, tint, wrong, SHADER_UNIFORM_VEC2);
    SetShaderValueMatrix(s, tint, m);
    SetShaderValueTexture(s, tint, k_tex2);
    CHECK(s_logs == 0);
    UnloadShader(s);
}

static void test_run_splitting_and_draw_paths(void)
{
    reset_batch();
    Shader s = load_basic();
    int tint = GetShaderLocation(s, "uTint");
    float v1[4] = { 1, 0, 0, 1 };
    float v2[4] = { 0, 1, 0, 1 };
    BeginShaderMode(s);
    SetShaderValue(s, tint, v1, SHADER_UNIFORM_VEC4);
    DrawTexturePro(k_tex, k_src, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    DrawTexturePro(k_tex, k_src, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    SetShaderValue(s, tint, v2, SHADER_UNIFORM_VEC4);
    DrawTexturePro(k_tex, k_src, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    EndShaderMode();
    DrawTexturePro(k_tex, k_src, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    BeginShaderMode(s);
    v2d_draw_quad(0, 0, 10, 10, 0xFFFFFFFFu);
    EndShaderMode();
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 4u);
    const V2dDrawCmd *c = v2d_batch_commands(&s_batch);
    CHECK(c[0].program == V2D_PROG_CUSTOM && c[0].quad_count == 2u);
    CHECK(c[1].program == V2D_PROG_CUSTOM && c[1].quad_count == 1u);
    CHECK(c[1].u.custom.uniform_offset != c[0].u.custom.uniform_offset);
    CHECK(c[2].program == V2D_PROG_RGBA && c[2].quad_count == 1u);
    CHECK(c[3].program == V2D_PROG_CUSTOM && c[3].quad_count == 1u);
    const float *u0 = (const float *)s_umem + c[0].u.custom.uniform_offset;
    const float *u1 = (const float *)s_umem + c[1].u.custom.uniform_offset;
    CHECK(u0[0] == 1.0f && u1[0] == 0.0f && u1[1] == 1.0f);

    /* Unload of an active shader flushes and returns to the default path. */
    BeginShaderMode(s);
    DrawTexturePro(k_tex, k_src, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    UnloadShader(s);
    CHECK(!IsShaderValid(s));
    CHECK(v2d__shader_active_slot() == -1);
    DrawTexturePro(k_tex, k_src, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    v2d_flush();
    int n = (int)v2d_batch_command_count(&s_batch);
    c = v2d_batch_commands(&s_batch);
    CHECK(c[n - 2].program == V2D_PROG_CUSTOM);
    CHECK(c[n - 1].program == V2D_PROG_RGBA);
}

static void test_location_limit_and_ring_overflow(void)
{
    reset_batch();
    Shader s = load_basic();
    char name[16];
    for (int i = 0; i < 16; i++) {
        snprintf(name, sizeof(name), "uN%d", i);
        CHECK(GetShaderLocation(s, name) == i);
    }
    s_logs = 0;
    CHECK(GetShaderLocation(s, "uN16") == -1);
    CHECK(s_logs == 1);

    /* Small uniform ring: custom draw with uniforms is skipped cleanly. */
    static uint8_t tiny_umem[16];
    V2dBatch tb;
    v2d_batch_init(&tb, s_vmem, sizeof(s_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    v2d_batch_set_uniform_ring(&tb, tiny_umem, sizeof(tiny_umem));
    v2d__draw_set_batch(&tb);
    BeginShaderMode(s);
    DrawTexturePro(k_tex, k_src, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    EndShaderMode();
    v2d_flush();
    CHECK(v2d_batch_command_count(&tb) == 0u);
    CHECK(v2d_batch_error(&tb) == 0);
    v2d__draw_set_batch(&s_batch);
    UnloadShader(s);
}

int main(void)
{
    test_invalid_and_defaults();
    test_load_variants_and_limits();
    test_locations_and_uniforms();
    test_run_splitting_and_draw_paths();
    test_location_limit_and_ring_overflow();
    if (s_failures) {
        fprintf(stderr, "test_shader: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_shader: ok\n");
    return 0;
}
