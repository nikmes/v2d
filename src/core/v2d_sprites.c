#include "raylib.h"
#include "v2d.h"
#include "v2d_batch.h"
#include "v2d_draw.h"
#include "v2d_font.h"

#include <math.h>

#if defined(__vita__)
/* newlib declares sincosf only under _GNU_SOURCE; the symbol is in libm. */
extern void sincosf(float, float *, float *);
#endif

static uint32_t sprite_pack_color(Color c)
{
    return ((uint32_t)c.r << 24) | ((uint32_t)c.g << 16) | ((uint32_t)c.b << 8) | (uint32_t)c.a;
}

extern int v2d__gfx_texture_is_cube(uint32_t handle) __attribute__((weak));
extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static int sprite_valid(Texture2D texture)
{
    if (v2d__gfx_texture_is_cube && v2d__gfx_texture_is_cube(texture.id)) {
        static int cube_warned;
        if (!cube_warned && TraceLog) {
            cube_warned = 1;
            TraceLog(LOG_WARNING, "SPRITES: cubemap textures cannot be drawn with DrawTexture*");
        }
        return 0;
    }
    return texture.id != 0u && texture.width > 0 && texture.height > 0;
}

static void sprite_begin(V2dBatch *b, Texture2D texture)
{
    if (v2d__draw_custom_begin(b, texture.id)) return;
    /* Glyph atlases are A8 mask pages; draw them with the mask program (raylib's
     * font atlas is RGBA and works through DrawTexturePro). */
    uint8_t program = v2d__font_is_page_handle(texture.id) ? V2D_PROG_MASK : V2D_PROG_RGBA;
    v2d_batch_set_state(b, program, v2d__draw_blend());
    v2d_batch_set_texture(b, texture.id);
}

static void sprite_quad(V2dBatch *b, Vector2 tl, Vector2 tr, Vector2 bl, Vector2 br,
                        float u0, float v0, float u1, float v1, uint32_t rgba)
{
    v2d_batch_add_quad_fast(b, tl.x, tl.y, tr.x, tr.y, bl.x, bl.y, br.x, br.y,
                            u0, v0, u1, v1, rgba);
}

void DrawTexturePro(Texture2D texture, Rectangle source, Rectangle dest, Vector2 origin,
                    float rotation, Color tint)
{
    V2dBatch *b = v2d__draw_batch();
    if (!b || !sprite_valid(texture)) return;

    float width = (float)texture.width;
    float height = (float)texture.height;
    int flipX = 0;
    if (source.width < 0.0f) {
        flipX = 1;
        source.width = -source.width;
    }
    if (source.height < 0.0f) source.y -= source.height;
    if (dest.width < 0.0f) dest.width = -dest.width;
    if (dest.height < 0.0f) dest.height = -dest.height;

    Vector2 tl, tr, bl, br;
    if (rotation == 0.0f) {
        float x = dest.x - origin.x;
        float y = dest.y - origin.y;
        tl = (Vector2){ x, y };
        tr = (Vector2){ x + dest.width, y };
        bl = (Vector2){ x, y + dest.height };
        br = (Vector2){ x + dest.width, y + dest.height };
    } else {
        float s = sinf(rotation * DEG2RAD);
        float c = cosf(rotation * DEG2RAD);
        float x = dest.x;
        float y = dest.y;
        float dx = -origin.x;
        float dy = -origin.y;
        tl = (Vector2){ x + dx * c - dy * s, y + dx * s + dy * c };
        tr = (Vector2){ x + (dx + dest.width) * c - dy * s,
                        y + (dx + dest.width) * s + dy * c };
        bl = (Vector2){ x + dx * c - (dy + dest.height) * s,
                        y + dx * s + (dy + dest.height) * c };
        br = (Vector2){ x + (dx + dest.width) * c - (dy + dest.height) * s,
                        y + (dx + dest.width) * s + (dy + dest.height) * c };
    }

    float u0 = source.x / width;
    float v0 = source.y / height;
    float u1 = (source.x + source.width) / width;
    float v1 = (source.y + source.height) / height;
    if (flipX) {
        float tmp = u0;
        u0 = u1;
        u1 = tmp;
    }

    sprite_begin(b, texture);
    sprite_quad(b, tl, tr, bl, br, u0, v0, u1, v1, sprite_pack_color(tint));
}

void DrawTextureV(Texture2D texture, Vector2 position, Color tint)
{
    Rectangle source = { 0.0f, 0.0f, (float)texture.width, (float)texture.height };
    Rectangle dest = { position.x, position.y, (float)texture.width, (float)texture.height };
    DrawTexturePro(texture, source, dest, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
}

void DrawTexture(Texture2D texture, int posX, int posY, Color tint)
{
    DrawTextureV(texture, (Vector2){ (float)posX, (float)posY }, tint);
}

void DrawTextureEx(Texture2D texture, Vector2 position, float rotation, float scale, Color tint)
{
    Rectangle source = { 0.0f, 0.0f, (float)texture.width, (float)texture.height };
    Rectangle dest = { position.x, position.y, (float)texture.width * scale,
                       (float)texture.height * scale };
    DrawTexturePro(texture, source, dest, (Vector2){ 0.0f, 0.0f }, rotation, tint);
}

void DrawTextureRec(Texture2D texture, Rectangle source, Vector2 position, Color tint)
{
    Rectangle dest = { position.x, position.y, fabsf(source.width), fabsf(source.height) };
    DrawTexturePro(texture, source, dest, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
}

typedef struct NpPoint {
    float x;
    float y;
} NpPoint;

static NpPoint np_to_world(float lx, float ly, Rectangle dest, Vector2 origin, float c, float s)
{
    float dx = lx - origin.x;
    float dy = ly - origin.y;
    return (NpPoint){ dest.x + dx * c - dy * s, dest.y + dx * s + dy * c };
}

static void np_emit(V2dBatch *b, float x0, float x1, float y0, float y1,
                    float u0, float u1, float v0, float v1, Rectangle dest, Vector2 origin,
                    float c, float s, uint32_t rgba)
{
    NpPoint tl = np_to_world(x0, y0, dest, origin, c, s);
    NpPoint tr = np_to_world(x1, y0, dest, origin, c, s);
    NpPoint bl = np_to_world(x0, y1, dest, origin, c, s);
    NpPoint br = np_to_world(x1, y1, dest, origin, c, s);
    sprite_quad(b, (Vector2){ tl.x, tl.y }, (Vector2){ tr.x, tr.y },
                (Vector2){ bl.x, bl.y }, (Vector2){ br.x, br.y }, u0, v0, u1, v1, rgba);
}

void DrawTextureNPatch(Texture2D texture, NPatchInfo info, Rectangle dest, Vector2 origin,
                       float rotation, Color tint)
{
    V2dBatch *b = v2d__draw_batch();
    if (!b || !sprite_valid(texture)) return;
    if (info.source.width == 0.0f || info.source.height == 0.0f) return;
    if (dest.width <= 0.0f || dest.height <= 0.0f) return;

    float tw = (float)texture.width;
    float th = (float)texture.height;
    Rectangle src = info.source;
    float patchWidth = dest.width;
    float patchHeight = dest.height;

    if (src.width < 0.0f) src.x -= src.width;
    if (src.height < 0.0f) src.y -= src.height;
    if (info.layout == NPATCH_THREE_PATCH_HORIZONTAL) patchHeight = src.height;
    if (info.layout == NPATCH_THREE_PATCH_VERTICAL) patchWidth = src.width;

    int drawCenter = 1;
    int drawMiddle = 1;
    float leftBorder = (float)info.left;
    float topBorder = (float)info.top;
    float rightBorder = (float)info.right;
    float bottomBorder = (float)info.bottom;

    if (patchWidth <= leftBorder + rightBorder && info.layout != NPATCH_THREE_PATCH_VERTICAL) {
        drawCenter = 0;
        float sum = leftBorder + rightBorder;
        leftBorder = sum > 0.0f ? (leftBorder / sum) * patchWidth : 0.0f;
        rightBorder = patchWidth - leftBorder;
    }
    if (patchHeight <= topBorder + bottomBorder && info.layout != NPATCH_THREE_PATCH_HORIZONTAL) {
        drawMiddle = 0;
        float sum = topBorder + bottomBorder;
        topBorder = sum > 0.0f ? (topBorder / sum) * patchHeight : 0.0f;
        bottomBorder = patchHeight - topBorder;
    }

    float ax = 0.0f, ay = 0.0f;
    float bx = leftBorder, by = topBorder;
    float cx = patchWidth - rightBorder, cy = patchHeight - bottomBorder;
    float dx = patchWidth, dy = patchHeight;

    float ua = src.x / tw, va = src.y / th;
    float ub = (src.x + leftBorder) / tw, vb = (src.y + topBorder) / th;
    float uc = (src.x + src.width - rightBorder) / tw;
    float vc = (src.y + src.height - bottomBorder) / th;
    float ud = (src.x + src.width) / tw, vd = (src.y + src.height) / th;

    uint32_t rgba = sprite_pack_color(tint);
    float rad = rotation * DEG2RAD;
    float cs = cosf(rad);
    float sn = sinf(rad);
    sprite_begin(b, texture);

    if (info.layout == NPATCH_THREE_PATCH_VERTICAL) {
        np_emit(b, ax, dx, ay, by, ua, ud, va, vb, dest, origin, cs, sn, rgba);
        if (drawCenter) np_emit(b, ax, dx, by, cy, ua, ud, vb, vc, dest, origin, cs, sn, rgba);
        np_emit(b, ax, dx, cy, dy, ua, ud, vc, vd, dest, origin, cs, sn, rgba);
    } else if (info.layout == NPATCH_THREE_PATCH_HORIZONTAL) {
        np_emit(b, ax, bx, ay, dy, ua, ub, va, vd, dest, origin, cs, sn, rgba);
        if (drawCenter) np_emit(b, bx, cx, ay, dy, ub, uc, va, vd, dest, origin, cs, sn, rgba);
        np_emit(b, cx, dx, ay, dy, uc, ud, va, vd, dest, origin, cs, sn, rgba);
    } else {
        np_emit(b, ax, bx, ay, by, ua, ub, va, vb, dest, origin, cs, sn, rgba);
        if (drawCenter) np_emit(b, bx, cx, ay, by, ub, uc, va, vb, dest, origin, cs, sn, rgba);
        np_emit(b, cx, dx, ay, by, uc, ud, va, vb, dest, origin, cs, sn, rgba);
        if (drawMiddle) {
            np_emit(b, ax, bx, by, cy, ua, ub, vb, vc, dest, origin, cs, sn, rgba);
            if (drawCenter) {
                np_emit(b, bx, cx, by, cy, ub, uc, vb, vc, dest, origin, cs, sn, rgba);
            }
            np_emit(b, cx, dx, by, cy, uc, ud, vb, vc, dest, origin, cs, sn, rgba);
        }
        np_emit(b, ax, bx, cy, dy, ua, ub, vc, vd, dest, origin, cs, sn, rgba);
        if (drawCenter) np_emit(b, bx, cx, cy, dy, ub, uc, vc, vd, dest, origin, cs, sn, rgba);
        np_emit(b, cx, dx, cy, dy, uc, ud, vc, vd, dest, origin, cs, sn, rgba);
    }
}

int GetTextureWidth(Texture2D texture)
{
    return texture.width;
}

int GetTextureHeight(Texture2D texture)
{
    return texture.height;
}

void v2d_draw_sprites(Texture2D texture, const V2dSprite *sprites, int count)
{
    V2dBatch *b = v2d__draw_batch();
    if (!b || !sprite_valid(texture) || !sprites || count <= 0) return;
    float tex_w = (float)texture.width;
    float tex_h = (float)texture.height;
    sprite_begin(b, texture);
    float prev_sx = 0.0f, prev_sy = 0.0f, prev_sw = 0.0f, prev_sh = 0.0f;
    int prev_flip = 0;
    int have_uv = 0;
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
    for (int i = 0; i < count; i++) {
        const V2dSprite *s = &sprites[i];
        Rectangle src = s->source;
        int flipX = 0;
        if (src.width < 0.0f) {
            flipX = 1;
            src.width = -src.width;
        }
        if (src.height < 0.0f) src.y -= src.height;
        float scale = s->scale;
        if (scale <= 0.0f) continue;
        float w = src.width * scale;
        float h = src.height * scale;
        if (!have_uv || src.x != prev_sx || src.y != prev_sy || src.width != prev_sw ||
            src.height != prev_sh || flipX != prev_flip) {
            u0 = src.x / tex_w;
            v0 = src.y / tex_h;
            u1 = (src.x + src.width) / tex_w;
            v1 = (src.y + src.height) / tex_h;
            if (flipX) {
                float t = u0;
                u0 = u1;
                u1 = t;
            }
            prev_sx = src.x;
            prev_sy = src.y;
            prev_sw = src.width;
            prev_sh = src.height;
            prev_flip = flipX;
            have_uv = 1;
        }
        float hw = w * 0.5f;
        float hh = h * 0.5f;
        float c = 1.0f;
        float sn = 0.0f;
        if (s->rotation != 0.0f) {
            sincosf(s->rotation * DEG2RAD, &sn, &c);
        }
        uint32_t rgba = sprite_pack_color(s->tint);
        float x0, y0, x1, y1, x2, y2, x3, y3;
        if (s->rotation == 0.0f) {
            x0 = s->position.x + (-hw);
            y0 = s->position.y + (-hh);
            x1 = s->position.x + hw;
            y1 = s->position.y + (-hh);
            x2 = s->position.x + (-hw);
            y2 = s->position.y + hh;
            x3 = s->position.x + hw;
            y3 = s->position.y + hh;
        } else {
            x0 = s->position.x + ((-hw) * c - (-hh) * sn);
            y0 = s->position.y + ((-hw) * sn + (-hh) * c);
            x1 = s->position.x + (hw * c - (-hh) * sn);
            y1 = s->position.y + (hw * sn + (-hh) * c);
            x2 = s->position.x + ((-hw) * c - hh * sn);
            y2 = s->position.y + ((-hw) * sn + hh * c);
            x3 = s->position.x + (hw * c - hh * sn);
            y3 = s->position.y + (hw * sn + hh * c);
        }
        v2d_batch_add_quad_fast(b, x0, y0, x1, y1, x2, y2, x3, y3,
                                u0, v0, u1, v1, rgba);
    }
}
