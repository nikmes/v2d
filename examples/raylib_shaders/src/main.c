#include <raylib.h>
#include <v2d.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>

unsigned int _newlib_heap_size_user = 64u * 1024u * 1024u;
const unsigned int sceUserMainThreadStackSize = 1u * 1024u * 1024u;

#define SW 960
#define SH 544

static int g_pass;
static int g_fail;

static void check(const char *name, int ok)
{
    if (ok) {
        g_pass++;
        TraceLog(LOG_INFO, "SHADER PASS %s", name);
    } else {
        g_fail++;
        TraceLog(LOG_ERROR, "SHADER FAIL %s", name);
    }
}

static const Color C_BG = { 16, 24, 48, 255 };
static const Color C_WHITE = { 255, 255, 255, 255 };

static int near(Color a, Color b, int tol)
{
    return abs((int)a.r - (int)b.r) <= tol && abs((int)a.g - (int)b.g) <= tol &&
           abs((int)a.b - (int)b.b) <= tol && abs((int)a.a - (int)b.a) <= tol;
}

static uint32_t hash_region(const Image *img, int y0)
{
    if (!img || !img->data) return 0u;
    const unsigned char *p = (const unsigned char *)img->data;
    uint32_t h = 2166136261u;
    for (int y = y0; y < img->height; y++) {
        const unsigned char *row = p + (size_t)y * (size_t)img->width * 4u;
        for (int x = 0; x < img->width * 4; x++) {
            h ^= row[x];
            h *= 16777619u;
        }
    }
    return h;
}

static void save_shot(const Image *img, const char *name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", v2d_user_dir(), name);
    bool ok = ExportImage(*img, path);
    TraceLog(LOG_INFO, "SHADER SHOT %s [%s] %s", name, path, ok ? "saved" : "failed");
}

static const char *FS_IDENTITY =
    "half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,\n"
    "           uniform sampler2D texture0 : TEXUNIT0) : COLOR\n"
    "{\n"
    "    half4 c = (half4)tex2D(texture0, vUV);\n"
    "    return c * vColor;\n"
    "}\n";

static const char *FS_TINT =
    "half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,\n"
    "           uniform sampler2D texture0 : TEXUNIT0,\n"
    "           uniform float4 uTint) : COLOR\n"
    "{\n"
    "    half4 c = (half4)tex2D(texture0, vUV);\n"
    "    return c * vColor * (half4)uTint;\n"
    "}\n";

static const char *FS_SCALAR =
    "half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,\n"
    "           uniform sampler2D texture0 : TEXUNIT0,\n"
    "           uniform float uTime,\n"
    "           uniform float uWeights[2],\n"
    "           uniform int uMode) : COLOR\n"
    "{\n"
    "    half4 c = (half4)tex2D(texture0, vUV);\n"
    "    float w = uWeights[0] + uWeights[1] + uTime;\n"
    "    float m = (uMode != 0) ? 1.0 : 0.5;\n"
    "    return half4(c.rgb * vColor.rgb * w * m, c.a);\n"
    "}\n";

static const char *FS_INT =
    "half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,\n"
    "           uniform sampler2D texture0 : TEXUNIT0,\n"
    "           uniform int uVal) : COLOR\n"
    "{\n"
    "    half4 c = (half4)tex2D(texture0, vUV);\n"
    "    float v = (float)uVal / 255.0;\n"
    "    return half4(c.rgb * vColor.rgb * v, c.a);\n"
    "}\n";

static const char *FS_MAT =
    "half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,\n"
    "           uniform sampler2D texture0 : TEXUNIT0,\n"
    "           uniform float4x4 uMat) : COLOR\n"
    "{\n"
    "    half4 c = (half4)tex2D(texture0, vUV);\n"
    "    float4 p = mul(uMat, float4(1.0, 1.0, 0.0, 1.0));\n"
    "    return half4(p.x * c.a, p.y * c.a, 0.0, 1.0) * vColor;\n"
    "}\n";

static const char *FS_MIX2 =
    "half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,\n"
    "           uniform sampler2D texture0 : TEXUNIT0,\n"
    "           uniform sampler2D texture1 : TEXUNIT1,\n"
    "           uniform float uMix) : COLOR\n"
    "{\n"
    "    half4 a = (half4)tex2D(texture0, vUV);\n"
    "    half4 b = (half4)tex2D(texture1, vUV);\n"
    "    float3 mixed = (float3)a.rgb * (1.0 - uMix) + (float3)b.rgb * uMix;\n"
    "    return half4((half3)mixed, a.a) * vColor;\n"
    "}\n";

static const char *FS_MASK =
    "half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,\n"
    "           uniform sampler2D texture0 : TEXUNIT0) : COLOR\n"
    "{\n"
    "    half4 t = (half4)tex2D(texture0, vUV);\n"
    "    return half4(vColor.rgb * t.a, vColor.a * t.a);\n"
    "}\n";

static const char *VS_OFFSET =
    "void main(float2 aPos, float2 aUV, float4 aColor,\n"
    "          uniform float4 uScreen, uniform float4 uOffset,\n"
    "          out float4 vPosition : POSITION, out float2 vUV : TEXCOORD0,\n"
    "          out half4 vColor : COLOR0)\n"
    "{\n"
    "    float2 px = aPos * 0.0625 + uOffset.xy;\n"
    "    float2 ndc = px * uScreen.xy + uScreen.zw;\n"
    "    vPosition = float4(ndc, 1.0, 1.0);\n"
    "    vUV = aUV;\n"
    "    vColor = (half4)aColor;\n"
    "}\n";

static Texture2D make_solid_texture(Color c)
{
    Image im = GenImageColor(8, 8, c);
    Texture2D t = LoadTextureFromImage(im);
    UnloadImage(im);
    return t;
}

static Image capture_end(void)
{
    EndDrawing();
    return LoadImageFromScreen();
}

int main(void)
{
    InitWindow(SW, SH, "v2d raylib_shaders");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    Texture2D white = make_solid_texture(C_WHITE);
    Texture2D blue = make_solid_texture((Color){ 0, 0, 255, 255 });
    const Rectangle src = { 0, 0, 8, 8 };
    const Rectangle dst = { 280, 160, 400, 224 };
    const int px = 480, py = 272;

    /* 1) Default reference + identity custom shader. */
    BeginDrawing();
    ClearBackground(C_BG);
    DrawTexturePro(white, src, dst, (Vector2){ 0, 0 }, 0.0f, C_WHITE);
    Image ref = capture_end();
    Color ref_px = GetImageColor(ref, px, py);
    uint32_t ref_hash = hash_region(&ref, 150);
    check("default_render", near(ref_px, C_WHITE, 2));

    Shader id = LoadShaderFromMemory(NULL, FS_IDENTITY);
    check("load_identity", IsShaderValid(id));
    if (IsShaderValid(id)) {
        BeginDrawing();
        ClearBackground(C_BG);
        BeginShaderMode(id);
        DrawTexturePro(white, src, dst, (Vector2){ 0, 0 }, 0.0f, C_WHITE);
        EndShaderMode();
        Image im = capture_end();
        check("identity_pixel", near(GetImageColor(im, px, py), ref_px, 2));
        check("identity_hash", hash_region(&im, 150) == ref_hash);
        save_shot(&im, "fx_shader_identity.png");
        UnloadImage(im);
        UnloadShader(id);
    }

    /* 2) Tint shader. */
    Shader tint = LoadShaderFromMemory(NULL, FS_TINT);
    check("load_tint", IsShaderValid(tint));
    int loc_tint = IsShaderValid(tint) ? GetShaderLocation(tint, "uTint") : -1;
    check("loc_tint", loc_tint >= 0);
    if (IsShaderValid(tint)) {
        float v[4] = { 1.0f, 0.5f, 0.25f, 1.0f };
        SetShaderValue(tint, loc_tint, v, SHADER_UNIFORM_VEC4);
        BeginDrawing();
        ClearBackground(C_BG);
        BeginShaderMode(tint);
        DrawTexturePro(white, src, dst, (Vector2){ 0, 0 }, 0.0f, C_WHITE);
        EndShaderMode();
        Image im = capture_end();
        Color c = GetImageColor(im, px, py);
        check("tint_pixel", near(c, (Color){ 255, 128, 64, 255 }, 4));
        save_shot(&im, "fx_shader_tint.png");
        UnloadImage(im);
    }

    /* 3) Load the remaining shaders before the combined probe frame. */
    Shader sc = LoadShaderFromMemory(NULL, FS_SCALAR);
    check("load_scalar", IsShaderValid(sc));
    int lt = IsShaderValid(sc) ? GetShaderLocation(sc, "uTime") : -1;
    int lw = IsShaderValid(sc) ? GetShaderLocation(sc, "uWeights") : -1;
    int lm = IsShaderValid(sc) ? GetShaderLocation(sc, "uMode") : -1;
    check("loc_scalar", lt >= 0 && lw >= 0 && lm >= 0);

    Shader sint = LoadShaderFromMemory(NULL, FS_INT);
    check("load_int", IsShaderValid(sint));
    int liv = IsShaderValid(sint) ? GetShaderLocation(sint, "uVal") : -1;
    check("loc_int", liv >= 0);

    Shader mat = LoadShaderFromMemory(NULL, FS_MAT);
    check("load_matrix", IsShaderValid(mat));
    int lmat = IsShaderValid(mat) ? GetShaderLocation(mat, "uMat") : -1;
    check("loc_matrix", lmat >= 0);

    Shader mix2 = LoadShaderFromMemory(NULL, FS_MIX2);
    check("load_mix2", IsShaderValid(mix2));
    int ltex1 = IsShaderValid(mix2) ? GetShaderLocation(mix2, "texture1") : -1;
    int lmix = IsShaderValid(mix2) ? GetShaderLocation(mix2, "uMix") : -1;
    check("loc_mix2", ltex1 >= 0 && lmix >= 0);

    Shader cv = LoadShaderFromMemory(VS_OFFSET, FS_IDENTITY);
    check("load_custom_vs", IsShaderValid(cv));
    int loff = IsShaderValid(cv) ? GetShaderLocation(cv, "uOffset") : -1;
    check("loc_uOffset", loff >= 0);

    Shader mask = LoadShaderFromMemory(NULL, FS_MASK);
    check("load_mask", IsShaderValid(mask));
    Shader bad = LoadShaderFromMemory(NULL, "this is not valid cg");
    check("invalid_rejected", !IsShaderValid(bad));

    char fpath[512];
    snprintf(fpath, sizeof(fpath), "%s/probe_fs.cg", v2d_user_dir());
    bool wrote = SaveFileText(fpath, FS_IDENTITY);
    check("file_write", wrote);
    Shader fsh = LoadShader(NULL, fpath);
    check("load_file", IsShaderValid(fsh));

    /* 4) Combined probe frame: tiles 80x64; row1 y=170, row2 y=300. */
    const float tx[10] = { 40, 130, 220, 310, 400, 490, 580, 670, 760, 850 };
    const float ty1 = 170, tw = 80, th = 64;
    BeginDrawing();
    ClearBackground(C_BG);

    if (IsShaderValid(tint)) {
        BeginShaderMode(tint);
        DrawTexturePro(white, src, (Rectangle){ tx[0], ty1, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        EndShaderMode();
    }
    if (IsShaderValid(sc)) {
        float t = 0.25f, w[2] = { 0.25f, 0.5f };
        int mode = 1;
        BeginShaderMode(sc);
        SetShaderValue(sc, lt, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValueV(sc, lw, w, SHADER_UNIFORM_FLOAT, 2);
        SetShaderValue(sc, lm, &mode, SHADER_UNIFORM_INT);
        DrawTexturePro(white, src, (Rectangle){ tx[1], ty1, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        mode = 0;
        SetShaderValue(sc, lm, &mode, SHADER_UNIFORM_INT);
        DrawTexturePro(white, src, (Rectangle){ tx[2], ty1, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        mode = 1;
        float w2[2] = { 0.125f, 0.125f };
        SetShaderValue(sc, lm, &mode, SHADER_UNIFORM_INT);
        SetShaderValueV(sc, lw, w2, SHADER_UNIFORM_FLOAT, 2);
        DrawTexturePro(white, src, (Rectangle){ tx[3], ty1, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        EndShaderMode();
    }
    if (IsShaderValid(sint)) {
        int iv = 255;
        BeginShaderMode(sint);
        SetShaderValue(sint, liv, &iv, SHADER_UNIFORM_INT);
        DrawTexturePro(white, src, (Rectangle){ tx[4], ty1, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        iv = 64;
        SetShaderValue(sint, liv, &iv, SHADER_UNIFORM_INT);
        DrawTexturePro(white, src, (Rectangle){ tx[5], ty1, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        EndShaderMode();
    }
    if (IsShaderValid(mat)) {
        Matrix m;
        memset(&m, 0, sizeof(m));
        m.m0 = 0.25f;
        m.m5 = 0.5f;
        m.m10 = 1.0f;
        m.m15 = 1.0f;
        BeginShaderMode(mat);
        SetShaderValueMatrix(mat, lmat, m);
        DrawTexturePro(white, src, (Rectangle){ tx[6], ty1, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        EndShaderMode();
    }
    if (IsShaderValid(mix2)) {
        float mixv = 0.5f;
        BeginShaderMode(mix2);
        SetShaderValue(mix2, lmix, &mixv, SHADER_UNIFORM_FLOAT);
        SetShaderValueTexture(mix2, ltex1, blue);
        DrawTexturePro(white, src, (Rectangle){ tx[7], ty1, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        EndShaderMode();
    }
    if (IsShaderValid(tint)) {
        float r[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
        BeginShaderMode(tint);
        SetShaderValue(tint, loc_tint, r, SHADER_UNIFORM_VEC4);
        DrawRectangle((int)tx[8], (int)ty1, (int)tw, (int)th, C_WHITE);
        EndShaderMode();
    }
    if (IsShaderValid(fsh)) {
        BeginShaderMode(fsh);
        DrawTexturePro(white, src, (Rectangle){ tx[9], ty1, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        EndShaderMode();
    }
    if (IsShaderValid(cv)) {
        float off[4] = { 0, 0, 0, 0 };
        BeginShaderMode(cv);
        SetShaderValue(cv, loff, off, SHADER_UNIFORM_VEC4);
        DrawTexturePro(white, src, (Rectangle){ 40, 300, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        EndShaderMode();
        off[0] = 80.0f;
        off[1] = 40.0f;
        BeginShaderMode(cv);
        SetShaderValue(cv, loff, off, SHADER_UNIFORM_VEC4);
        DrawTexturePro(white, src, (Rectangle){ 220, 300, 40, 40 }, (Vector2){ 0, 0 }, 0, C_WHITE);
        EndShaderMode();
    }
    /* Mid-frame switching: default -> custom tint green -> default. */
    DrawTexturePro(white, src, (Rectangle){ 400, 300, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
    if (IsShaderValid(tint)) {
        float g[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
        BeginShaderMode(tint);
        SetShaderValue(tint, loc_tint, g, SHADER_UNIFORM_VEC4);
        DrawTexturePro(white, src, (Rectangle){ 490, 300, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
        EndShaderMode();
    }
    DrawTexturePro(white, src, (Rectangle){ 580, 300, tw, th }, (Vector2){ 0, 0 }, 0, C_WHITE);
    Image grid = capture_end();

    check("grid_tint", near(GetImageColor(grid, (int)tx[0] + 40, (int)ty1 + 32),
                            (Color){ 255, 128, 64, 255 }, 5));
    check("scalar_one", near(GetImageColor(grid, (int)tx[1] + 40, (int)ty1 + 32),
                             (Color){ 255, 255, 255, 255 }, 4));
    check("scalar_int_mode", near(GetImageColor(grid, (int)tx[2] + 40, (int)ty1 + 32),
                                  (Color){ 128, 128, 128, 255 }, 4));
    check("scalar_array", near(GetImageColor(grid, (int)tx[3] + 40, (int)ty1 + 32),
                               (Color){ 128, 128, 128, 255 }, 4));
    check("int_uniform_255", near(GetImageColor(grid, (int)tx[4] + 40, (int)ty1 + 32),
                                  (Color){ 255, 255, 255, 255 }, 4));
    check("int_uniform_64", near(GetImageColor(grid, (int)tx[5] + 40, (int)ty1 + 32),
                                 (Color){ 64, 64, 64, 255 }, 4));
    check("matrix_pixel", near(GetImageColor(grid, (int)tx[6] + 40, (int)ty1 + 32),
                               (Color){ 64, 128, 0, 255 }, 5));
    check("texture2_pixel", near(GetImageColor(grid, (int)tx[7] + 40, (int)ty1 + 32),
                                 (Color){ 128, 128, 255, 255 }, 5));
    check("shape_tint", near(GetImageColor(grid, (int)tx[8] + 40, (int)ty1 + 32),
                             (Color){ 255, 0, 0, 255 }, 4));
    check("file_tile", near(GetImageColor(grid, (int)tx[9] + 40, (int)ty1 + 32),
                            (Color){ 255, 255, 255, 255 }, 4));
    check("custom_vs_identity", near(GetImageColor(grid, 80, 332), C_WHITE, 4));
    check("custom_vs_offset_old", near(GetImageColor(grid, 230, 310), C_BG, 2));
    check("custom_vs_offset_new", near(GetImageColor(grid, 330, 370), C_WHITE, 4));
    check("switch_default_left", near(GetImageColor(grid, 440, 332), C_WHITE, 2));
    check("switch_custom_mid", near(GetImageColor(grid, 530, 332), (Color){ 0, 255, 0, 255 }, 4));
    check("switch_default_right", near(GetImageColor(grid, 620, 332), C_WHITE, 2));
    save_shot(&grid, "fx_shader_grid.png");
    UnloadImage(grid);

    /* 5) A8 text under the mask-style custom shader. */
    BeginDrawing();
    ClearBackground(C_BG);
    DrawText("V2D SHADER", 160, 200, 64, C_WHITE);
    Image text_ref = capture_end();
    uint32_t text_hash = hash_region(&text_ref, 150);
    UnloadImage(text_ref);
    if (IsShaderValid(mask)) {
        BeginDrawing();
        ClearBackground(C_BG);
        BeginShaderMode(mask);
        DrawText("V2D SHADER", 160, 200, 64, C_WHITE);
        EndShaderMode();
        Image im = capture_end();
        check("mask_text_hash", hash_region(&im, 150) == text_hash);
        save_shot(&im, "fx_shader_text.png");
        UnloadImage(im);
    }

    /* 6) File-loaded identity shader matches the default frame hash. */
    if (IsShaderValid(fsh)) {
        BeginDrawing();
        ClearBackground(C_BG);
        BeginShaderMode(fsh);
        DrawTexturePro(white, src, dst, (Vector2){ 0, 0 }, 0.0f, C_WHITE);
        EndShaderMode();
        Image im = capture_end();
        check("file_hash", hash_region(&im, 150) == ref_hash);
        UnloadImage(im);
    }
    FileRemove(fpath);

    /* 7) Invalid shader fallback equals the default frame hash. */
    BeginDrawing();
    ClearBackground(C_BG);
    BeginShaderMode(bad);
    DrawTexturePro(white, src, dst, (Vector2){ 0, 0 }, 0.0f, C_WHITE);
    EndShaderMode();
    Image im = capture_end();
    check("invalid_fallback", hash_region(&im, 150) == ref_hash);
    UnloadImage(im);

    if (IsShaderValid(id)) UnloadShader(id);
    if (IsShaderValid(tint)) UnloadShader(tint);
    if (IsShaderValid(sc)) UnloadShader(sc);
    if (IsShaderValid(sint)) UnloadShader(sint);
    if (IsShaderValid(mat)) UnloadShader(mat);
    if (IsShaderValid(mix2)) UnloadShader(mix2);
    if (IsShaderValid(cv)) UnloadShader(cv);
    if (IsShaderValid(mask)) UnloadShader(mask);
    if (IsShaderValid(fsh)) UnloadShader(fsh);
    UnloadImage(ref);
    UnloadTexture(white);
    UnloadTexture(blue);
    TraceLog(LOG_INFO, "SHADERS DONE pass=%d fail=%d", g_pass, g_fail);
    CloseWindow();
    return 0;
}
