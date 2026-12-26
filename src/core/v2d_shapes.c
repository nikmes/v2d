#include "raylib.h"
#include "v2d_batch.h"
#include "v2d_draw.h"
#include "v2d_shader.h"

#include <math.h>
#include <stddef.h>

extern Texture2D LoadTextureFromImage(Image image) __attribute__((weak));
extern int v2d__gfx_texture_is_valid(uint32_t handle) __attribute__((weak));
extern int v2d__font_is_page_handle(uint32_t handle) __attribute__((weak));
extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

/* ---- shapes texture state (raylib SetShapesTexture/GetShapesTexture) ---- */
static Texture2D s_shapes_tex;
static Rectangle s_shapes_rec = { 0.0f, 0.0f, 1.0f, 1.0f };
static int s_shapes_custom;
static int s_shapes_invalid_logged;

static void shapes_default_texture(void)
{
    if (s_shapes_tex.id != 0u) return;
    if (LoadTextureFromImage) {
        static uint8_t white_px[4] = { 255, 255, 255, 255 };
        Image im = { white_px, 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        Texture2D t = LoadTextureFromImage(im);
        if (t.id != 0u) {
            s_shapes_tex = t;
            if (s_shapes_tex.width <= 0) s_shapes_tex.width = 1;
            if (s_shapes_tex.height <= 0) s_shapes_tex.height = 1;
            return;
        }
    }
    s_shapes_tex.id = 1u;
    s_shapes_tex.width = 1;
    s_shapes_tex.height = 1;
    s_shapes_tex.mipmaps = 1;
    s_shapes_tex.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
}

Texture2D GetShapesTexture(void)
{
    if (!s_shapes_custom) shapes_default_texture();
    return s_shapes_tex;
}

Rectangle GetShapesTextureRectangle(void)
{
    return s_shapes_rec;
}

void SetShapesTexture(Texture2D texture, Rectangle source)
{
    int valid = texture.id != 0u && source.width > 0.0f && source.height > 0.0f;
    if (valid && v2d__gfx_texture_is_valid && !v2d__gfx_texture_is_valid(texture.id)) valid = 0;
    if (!valid) {
        if (texture.id != 0u && !s_shapes_invalid_logged && TraceLog) {
            s_shapes_invalid_logged = 1;
            TraceLog(LOG_WARNING, "SHAPES: SetShapesTexture: invalid texture or rect, using default");
        }
        s_shapes_custom = 0;
        s_shapes_tex.id = 0u;
        s_shapes_tex.width = 0;
        s_shapes_tex.height = 0;
        s_shapes_rec = (Rectangle){ 0.0f, 0.0f, 1.0f, 1.0f };
        return;
    }
    s_shapes_tex = texture;
    if (s_shapes_tex.width <= 0) s_shapes_tex.width = 1;
    if (s_shapes_tex.height <= 0) s_shapes_tex.height = 1;
    s_shapes_rec = source;
    s_shapes_custom = 1;
}

#define SMOOTH_CIRCLE_ERROR_RATE 0.5f

static uint32_t pack_color(Color c)
{
    return ((uint32_t)c.r << 24) | ((uint32_t)c.g << 16) | ((uint32_t)c.b << 8) | (uint32_t)c.a;
}

static void ensure_solid(V2dBatch *b)
{
    if (!b) return;
    uint8_t blend = v2d__blend_state;
    if (v2d__shader_active_slot() >= 0) {
        Texture2D tex = (s_shapes_custom && s_shapes_tex.id != 0u) ? s_shapes_tex
                                                                   : GetShapesTexture();
        if (v2d__draw_custom_begin(b, tex.id)) return;
    }
    if (s_shapes_custom && s_shapes_tex.id != 0u) {
        uint8_t prog = (v2d__font_is_page_handle && v2d__font_is_page_handle(s_shapes_tex.id))
                           ? V2D_PROG_MASK : V2D_PROG_RGBA;
        v2d_batch_set_state(b, prog, blend);
        v2d_batch_set_texture(b, s_shapes_tex.id);
    } else {
        if (b->run_open && b->program == V2D_PROG_SOLID && b->blend == blend) return;
        v2d_batch_set_state(b, V2D_PROG_SOLID, blend);
    }
}

static void apply_shape_uv(V2dBatchVert *v, int n)
{
    if (!s_shapes_custom || n <= 0) return;
    float minx = v[0].x, maxx = v[0].x, miny = v[0].y, maxy = v[0].y;
    for (int i = 1; i < n; i++) {
        if (v[i].x < minx) minx = v[i].x;
        if (v[i].x > maxx) maxx = v[i].x;
        if (v[i].y < miny) miny = v[i].y;
        if (v[i].y > maxy) maxy = v[i].y;
    }
    float dw = maxx - minx;
    float dh = maxy - miny;
    float tw = (float)(s_shapes_tex.width > 0 ? s_shapes_tex.width : 1);
    float th = (float)(s_shapes_tex.height > 0 ? s_shapes_tex.height : 1);
    for (int i = 0; i < n; i++) {
        float u = dw > 1e-6f ? (v[i].x - minx) / dw : 0.0f;
        float w = dh > 1e-6f ? (v[i].y - miny) / dh : 0.0f;
        v[i].u = (s_shapes_rec.x + u * s_shapes_rec.width) / tw;
        v[i].v = (s_shapes_rec.y + w * s_shapes_rec.height) / th;
    }
}

static void emit_tri(V2dBatch *b, float x0, float y0, float x1, float y1, float x2, float y2,
                     Color c0, Color c1, Color c2)
{
    if (!b) return;
    ensure_solid(b);
    if (!s_shapes_custom && c0.r == c1.r && c0.r == c2.r && c0.g == c1.g && c0.g == c2.g &&
        c0.b == c1.b && c0.b == c2.b && c0.a == c1.a && c0.a == c2.a) {
        v2d_batch_add_tri_solid(b, x0, y0, x1, y1, x2, y2, pack_color(c0));
        return;
    }
    V2dBatchVert v[3] = {
        { x0, y0, 0.0f, 0.0f, pack_color(c0) },
        { x1, y1, 0.0f, 0.0f, pack_color(c1) },
        { x2, y2, 0.0f, 0.0f, pack_color(c2) },
    };
    apply_shape_uv(v, 3);
    v2d_batch_add_triangle_verts(b, v);
}

static void emit_quad4(V2dBatch *b, const V2dBatchVert v[4])
{
    if (!b) return;
    ensure_solid(b);
    if (!s_shapes_custom && v[0].rgba == v[1].rgba && v[0].rgba == v[2].rgba &&
        v[0].rgba == v[3].rgba) {
        v2d_batch_add_quad_fast(b, v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y,
                                v[3].x, v[3].y, 0.0f, 0.0f, 0.0f, 0.0f, v[0].rgba);
        return;
    }
    V2dBatchVert out[4] = { v[0], v[1], v[2], v[3] };
    apply_shape_uv(out, 4);
    v2d_batch_add_quad_verts(b, out);
}

static void emit_rect(V2dBatch *b, float x, float y, float w, float h, Color color)
{
    if (!b) return;
    ensure_solid(b);
    if (!s_shapes_custom) {
        v2d_batch_add_quad(b, x, y, w, h, pack_color(color));
        return;
    }
    uint32_t rgba = pack_color(color);
    V2dBatchVert v[4] = {
        { x, y, 0.0f, 0.0f, rgba },
        { x + w, y, 0.0f, 0.0f, rgba },
        { x, y + h, 0.0f, 0.0f, rgba },
        { x + w, y + h, 0.0f, 0.0f, rgba },
    };
    apply_shape_uv(v, 4);
    v2d_batch_add_quad_verts(b, v);
}

static V2dBatchVert vert_xy_color(float x, float y, Color c)
{
    V2dBatchVert v = { x, y, 0.0f, 0.0f, pack_color(c) };
    return v;
}

static int circle_segments(float radius, float startAngle, float endAngle, int segments)
{
    int minSegments = (int)ceilf((endAngle - startAngle) / 90.0f);
    if (minSegments < 1) minSegments = 1;
    if (segments < minSegments) {
        float t = 1.0f - SMOOTH_CIRCLE_ERROR_RATE / radius;
        if (t > 1.0f) t = 1.0f;
        if (t < -1.0f) t = -1.0f;
        float th = acosf(2.0f * t * t - 1.0f);
        if (th > 1e-5f) {
            segments = (int)ceilf((endAngle - startAngle) * (2.0f * PI / th) / 360.0f);
        }
        if (segments <= 0) segments = minSegments;
    }
    if (segments < 1) segments = 1;
    return segments;
}

static void normalize_ring_angles(float *startAngle, float *endAngle, int *show_caps)
{
    if (*endAngle < *startAngle) {
        float tmp = *startAngle;
        *startAngle = *endAngle;
        *endAngle = tmp;
    }
    if (show_caps) *show_caps = 1;
    if (*endAngle - *startAngle >= 360.0f) {
        *endAngle = *startAngle + 360.0f;
        if (show_caps) *show_caps = 0;
    }
}

static void normalize_arc_angles(float *startAngle, float *endAngle, int *show_caps,
                                 int caps_on_full_circle)
{
    if (*endAngle < *startAngle) {
        float tmp = *startAngle;
        *startAngle = *endAngle;
        *endAngle = tmp;
    }
    if (show_caps) *show_caps = 1;
    if (*endAngle - *startAngle >= 360.0f) {
        *endAngle = *startAngle + 360.0f;
        if (show_caps) *show_caps = caps_on_full_circle;
    }
}

static Vector2 polar_vec(Vector2 center, float radius, float angle_deg)
{
    float a = angle_deg * DEG2RAD;
    return (Vector2){ center.x + cosf(a) * radius, center.y + sinf(a) * radius };
}

static void arc_band(V2dBatch *b, Vector2 center, float inner, float outer, float start_deg,
                     float end_deg, int segments, Color color)
{
    float step = (end_deg - start_deg) / (float)segments;
    float angle = start_deg;
    for (int i = 0; i < segments; i++) {
        float next = angle + step;
        Vector2 o0 = polar_vec(center, outer, angle);
        Vector2 o1 = polar_vec(center, outer, next);
        Vector2 i0 = polar_vec(center, inner, angle);
        Vector2 i1 = polar_vec(center, inner, next);
        V2dBatchVert v[4] = {
            vert_xy_color(o0.x, o0.y, color),
            vert_xy_color(o1.x, o1.y, color),
            vert_xy_color(i0.x, i0.y, color),
            vert_xy_color(i1.x, i1.y, color),
        };
        emit_quad4(b, v);
        angle = next;
    }
}

/* Radial cap quad at `angle`, spanning radii r0..r1, `thick` wide along the arc.
 * dir +1 extends toward increasing angle, -1 toward decreasing angle. */
static void cap_quad(V2dBatch *b, Vector2 center, float r0, float r1, float angle, int dir,
                     float thick, float max_delta, Color color)
{
    float d0 = RAD2DEG * thick / (r0 > 1e-6f ? r0 : 1e-6f);
    float d1 = RAD2DEG * thick / (r1 > 1e-6f ? r1 : 1e-6f);
    if (d0 > max_delta) d0 = max_delta;
    if (d1 > max_delta) d1 = max_delta;
    Vector2 p0 = polar_vec(center, r0, angle);
    Vector2 p1 = polar_vec(center, r1, angle);
    Vector2 p2 = polar_vec(center, r0, angle + (float)dir * d0);
    Vector2 p3 = polar_vec(center, r1, angle + (float)dir * d1);
    V2dBatchVert v[4] = {
        vert_xy_color(p0.x, p0.y, color),
        vert_xy_color(p1.x, p1.y, color),
        vert_xy_color(p2.x, p2.y, color),
        vert_xy_color(p3.x, p3.y, color),
    };
    emit_quad4(b, v);
}

/* ---- pixels and lines ---- */

void DrawPixel(int posX, int posY, Color color)
{
    DrawPixelV((Vector2){ (float)posX, (float)posY }, color);
}

void DrawPixelV(Vector2 position, Color color)
{
    emit_rect(v2d__draw_batch(), position.x, position.y, 1.0f, 1.0f, color);
}

void DrawLineEx(Vector2 startPos, Vector2 endPos, float thick, Color color)
{
    if (thick <= 0.0f) return;
    float dx = endPos.x - startPos.x;
    float dy = endPos.y - startPos.y;
    float length = sqrtf(dx * dx + dy * dy);
    if (length <= 0.0f) return;
    float scale = thick / (2.0f * length);
    float rx = -scale * dy;
    float ry = scale * dx;

    V2dBatchVert v[4] = {
        vert_xy_color(startPos.x - rx, startPos.y - ry, color),
        vert_xy_color(endPos.x - rx, endPos.y - ry, color),
        vert_xy_color(startPos.x + rx, startPos.y + ry, color),
        vert_xy_color(endPos.x + rx, endPos.y + ry, color),
    };
    emit_quad4(v2d__draw_batch(), v);
}

void DrawLineV(Vector2 startPos, Vector2 endPos, Color color)
{
    DrawLineEx(startPos, endPos, 1.0f, color);
}

void DrawLine(int startPosX, int startPosY, int endPosX, int endPosY, Color color)
{
    DrawLineEx((Vector2){ (float)startPosX, (float)startPosY },
               (Vector2){ (float)endPosX, (float)endPosY }, 1.0f, color);
}

void DrawLineStrip(const Vector2 *points, int pointCount, Color color)
{
    if (!points || pointCount < 2) return;
    for (int i = 0; i < pointCount - 1; i++) {
        DrawLineV(points[i], points[i + 1], color);
    }
}

/* ---- rectangles ---- */

void DrawRectangleV(Vector2 position, Vector2 size, Color color)
{
    emit_rect(v2d__draw_batch(), position.x, position.y, size.x, size.y, color);
}

void DrawRectangle(int posX, int posY, int width, int height, Color color)
{
    DrawRectangleV((Vector2){ (float)posX, (float)posY }, (Vector2){ (float)width, (float)height },
                   color);
}

void DrawRectangleRec(Rectangle rec, Color color)
{
    DrawRectangleV((Vector2){ rec.x, rec.y }, (Vector2){ rec.width, rec.height }, color);
}

void DrawRectanglePro(Rectangle rec, Vector2 origin, float rotation, Color color)
{
    Vector2 tl, tr, bl, br;
    if (rotation == 0.0f) {
        float x = rec.x - origin.x;
        float y = rec.y - origin.y;
        tl = (Vector2){ x, y };
        tr = (Vector2){ x + rec.width, y };
        bl = (Vector2){ x, y + rec.height };
        br = (Vector2){ x + rec.width, y + rec.height };
    } else {
        float s = sinf(rotation * DEG2RAD);
        float c = cosf(rotation * DEG2RAD);
        float dx = -origin.x;
        float dy = -origin.y;
        tl = (Vector2){ rec.x + dx * c - dy * s, rec.y + dx * s + dy * c };
        tr = (Vector2){ rec.x + (dx + rec.width) * c - dy * s,
                        rec.y + (dx + rec.width) * s + dy * c };
        bl = (Vector2){ rec.x + dx * c - (dy + rec.height) * s,
                        rec.y + dx * s + (dy + rec.height) * c };
        br = (Vector2){ rec.x + (dx + rec.width) * c - (dy + rec.height) * s,
                        rec.y + (dx + rec.width) * s + (dy + rec.height) * c };
    }

    V2dBatchVert v[4] = {
        vert_xy_color(tl.x, tl.y, color),
        vert_xy_color(tr.x, tr.y, color),
        vert_xy_color(bl.x, bl.y, color),
        vert_xy_color(br.x, br.y, color),
    };
    emit_quad4(v2d__draw_batch(), v);
}

void DrawRectangleGradientV(int posX, int posY, int width, int height, Color top, Color bottom)
{
    DrawRectangleGradientEx((Rectangle){ (float)posX, (float)posY, (float)width, (float)height },
                            top, bottom, bottom, top);
}

void DrawRectangleGradientH(int posX, int posY, int width, int height, Color left, Color right)
{
    DrawRectangleGradientEx((Rectangle){ (float)posX, (float)posY, (float)width, (float)height },
                            left, left, right, right);
}

void DrawRectangleGradientEx(Rectangle rec, Color col1, Color col2, Color col3, Color col4)
{
    /* raylib color order: col1 TL, col2 BL, col3 BR, col4 TR. */
    V2dBatchVert v[4] = {
        vert_xy_color(rec.x, rec.y, col1),
        vert_xy_color(rec.x + rec.width, rec.y, col4),
        vert_xy_color(rec.x, rec.y + rec.height, col2),
        vert_xy_color(rec.x + rec.width, rec.y + rec.height, col3),
    };
    emit_quad4(v2d__draw_batch(), v);
}

void DrawRectangleLines(int posX, int posY, int width, int height, Color color)
{
    DrawRectangleLinesEx((Rectangle){ (float)posX, (float)posY, (float)width, (float)height }, 1.0f,
                         color);
}

void DrawRectangleLinesEx(Rectangle rec, float thick, Color color)
{
    if (thick <= 0.0f) return;
    if (thick > rec.width / 2.0f || thick > rec.height / 2.0f) {
        if (rec.width >= rec.height) thick = rec.height / 2.0f;
        else thick = rec.width / 2.0f;
    }
    if (thick <= 0.0f) return;

    DrawRectangleRec((Rectangle){ rec.x, rec.y, rec.width, thick }, color);
    DrawRectangleRec((Rectangle){ rec.x, rec.y - thick + rec.height, rec.width, thick }, color);
    DrawRectangleRec((Rectangle){ rec.x, rec.y + thick, thick, rec.height - thick * 2.0f }, color);
    DrawRectangleRec((Rectangle){ rec.x - thick + rec.width, rec.y + thick, thick,
                                  rec.height - thick * 2.0f }, color);
}

/* ---- triangles ---- */

void DrawTriangleGradient(Vector2 v1, Vector2 v2, Vector2 v3, Color c1, Color c2, Color c3)
{
    V2dBatch *b = v2d__draw_batch();
    if (b && !s_shapes_custom && c1.r == c2.r && c1.r == c3.r && c1.g == c2.g &&
        c1.g == c3.g && c1.b == c2.b && c1.b == c3.b && c1.a == c2.a && c1.a == c3.a) {
        ensure_solid(b);
        v2d_batch_add_tri_color(b, v1.x, v1.y, v2.x, v2.y, v3.x, v3.y,
                                v2d_batch_color_word(pack_color(c1)));
        return;
    }
    emit_tri(b, v1.x, v1.y, v2.x, v2.y, v3.x, v3.y, c1, c2, c3);
}

void DrawTriangle(Vector2 v1, Vector2 v2, Vector2 v3, Color color)
{
    DrawTriangleGradient(v1, v2, v3, color, color, color);
}

void DrawTriangleLines(Vector2 v1, Vector2 v2, Vector2 v3, Color color)
{
    DrawLineV(v1, v2, color);
    DrawLineV(v2, v3, color);
    DrawLineV(v3, v1, color);
}

void DrawTriangleLinesEx(Vector2 v1, Vector2 v2, Vector2 v3, float thick, Color color)
{
    Vector2 e1 = { v2.x - v3.x, v2.y - v3.y };
    Vector2 e2 = { v3.x - v1.x, v3.y - v1.y };
    Vector2 e3 = { v1.x - v2.x, v1.y - v2.y };
    float e1Len = sqrtf(e1.x * e1.x + e1.y * e1.y);
    float e2Len = sqrtf(e2.x * e2.x + e2.y * e2.y);
    float e3Len = sqrtf(e3.x * e3.x + e3.y * e3.y);
    float perimeter = e1Len + e2Len + e3Len;
    if (perimeter <= 0.0f) return;
    float semi = perimeter / 2.0f;

    Vector2 incenter = {
        (e1Len * v1.x + e2Len * v2.x + e3Len * v3.x) / perimeter,
        (e1Len * v1.y + e2Len * v2.y + e3Len * v3.y) / perimeter
    };
    float inradius = sqrtf(((semi - e1Len) * (semi - e2Len) * (semi - e3Len)) / semi);
    if (inradius <= 0.0f) return;

    float scale = 1.0f - thick / inradius;
    if (scale <= 0.0f) {
        DrawTriangle(v1, v2, v3, color);
        return;
    }

    Vector2 v4 = { incenter.x + (v1.x - incenter.x) * scale,
                   incenter.y + (v1.y - incenter.y) * scale };
    Vector2 v5 = { incenter.x + (v2.x - incenter.x) * scale,
                   incenter.y + (v2.y - incenter.y) * scale };
    Vector2 v6 = { incenter.x + (v3.x - incenter.x) * scale,
                   incenter.y + (v3.y - incenter.y) * scale };

    if (thick < 0.0f) {
        Vector2 tmp = v1;
        v1 = v4;
        v4 = tmp;
        tmp = v2;
        v2 = v5;
        v5 = tmp;
        tmp = v3;
        v3 = v6;
        v6 = tmp;
    }

    V2dBatch *b = v2d__draw_batch();
    V2dBatchVert q0[4] = {
        vert_xy_color(v1.x, v1.y, color), vert_xy_color(v2.x, v2.y, color),
        vert_xy_color(v4.x, v4.y, color), vert_xy_color(v5.x, v5.y, color),
    };
    emit_quad4(b, q0);
    V2dBatchVert q1[4] = {
        vert_xy_color(v2.x, v2.y, color), vert_xy_color(v3.x, v3.y, color),
        vert_xy_color(v5.x, v5.y, color), vert_xy_color(v6.x, v6.y, color),
    };
    emit_quad4(b, q1);
    V2dBatchVert q2[4] = {
        vert_xy_color(v3.x, v3.y, color), vert_xy_color(v1.x, v1.y, color),
        vert_xy_color(v6.x, v6.y, color), vert_xy_color(v4.x, v4.y, color),
    };
    emit_quad4(b, q2);
}

void DrawTriangleFan(const Vector2 *points, int pointCount, Color color)
{
    if (!points || pointCount < 3) return;
    for (int i = 1; i < pointCount - 1; i++) {
        DrawTriangle(points[0], points[i], points[i + 1], color);
    }
}

void DrawTriangleStrip(const Vector2 *points, int pointCount, Color color)
{
    if (!points || pointCount < 3) return;
    for (int i = 2; i < pointCount; i++) {
        if ((i % 2) == 0) DrawTriangle(points[i], points[i - 2], points[i - 1], color);
        else DrawTriangle(points[i], points[i - 1], points[i - 2], color);
    }
}

/* ---- polygons ---- */

void DrawPoly(Vector2 center, int sides, float radius, float rotation, Color color)
{
    if (sides < 3) sides = 3;
    float centralAngle = rotation * DEG2RAD;
    float angleStep = 360.0f / (float)sides * DEG2RAD;
    for (int i = 0; i < sides; i++) {
        float nextAngle = centralAngle + angleStep;
        Vector2 p1 = { center.x + cosf(centralAngle) * radius, center.y + sinf(centralAngle) * radius };
        Vector2 p2 = { center.x + cosf(nextAngle) * radius, center.y + sinf(nextAngle) * radius };
        DrawTriangle(center, p1, p2, color);
        centralAngle = nextAngle;
    }
}

void DrawPolyLines(Vector2 center, int sides, float radius, float rotation, Color color)
{
    if (sides < 3) sides = 3;
    float centralAngle = rotation * DEG2RAD;
    float angleStep = 360.0f / (float)sides * DEG2RAD;
    for (int i = 0; i < sides; i++) {
        float nextAngle = centralAngle + angleStep;
        Vector2 p1 = { center.x + cosf(centralAngle) * radius, center.y + sinf(centralAngle) * radius };
        Vector2 p2 = { center.x + cosf(nextAngle) * radius, center.y + sinf(nextAngle) * radius };
        DrawLineV(p1, p2, color);
        centralAngle = nextAngle;
    }
}

void DrawPolyLinesEx(Vector2 center, int sides, float radius, float rotation, float thick,
                     Color color)
{
    if (sides < 3) sides = 3;
    float centralAngle = rotation * DEG2RAD;
    float exteriorAngle = 360.0f / (float)sides * DEG2RAD;
    float apothem = radius * cosf(DEG2RAD * 180.0f / (float)sides);
    float outerRadius, innerRadius;
    if (thick >= 0.0f) {
        outerRadius = radius;
        innerRadius = fmaxf(0.0f, radius - thick * (radius / apothem));
    } else {
        thick = -thick;
        outerRadius = radius + thick * (radius / apothem);
        innerRadius = radius;
    }

    V2dBatch *b = v2d__draw_batch();
    for (int i = 0; i < sides; i++) {
        float a0 = centralAngle;
        float a1 = centralAngle + exteriorAngle;
        centralAngle = a1;
        Vector2 o0 = { center.x + cosf(a0) * outerRadius, center.y + sinf(a0) * outerRadius };
        Vector2 o1 = { center.x + cosf(a1) * outerRadius, center.y + sinf(a1) * outerRadius };
        Vector2 i0 = { center.x + cosf(a0) * innerRadius, center.y + sinf(a0) * innerRadius };
        Vector2 i1 = { center.x + cosf(a1) * innerRadius, center.y + sinf(a1) * innerRadius };
        V2dBatchVert v[4] = {
            vert_xy_color(o0.x, o0.y, color),
            vert_xy_color(o1.x, o1.y, color),
            vert_xy_color(i0.x, i0.y, color),
            vert_xy_color(i1.x, i1.y, color),
        };
        emit_quad4(b, v);
    }
}

/* ---- circles ---- */

void DrawCircleSector(Vector2 center, float radius, float startAngle, float endAngle,
                      int segments, Color color)
{
    if (startAngle == endAngle || radius <= 0.0f) return;
    normalize_ring_angles(&startAngle, &endAngle, NULL);
    segments = circle_segments(radius, startAngle, endAngle, segments);
    float step = (endAngle - startAngle) / (float)segments;
    float stepRad = step * DEG2RAD;
    float cs = cosf(stepRad);
    float sn = sinf(stepRad);
    float a0 = startAngle * DEG2RAD;
    float rx = cosf(a0) * radius;
    float ry = sinf(a0) * radius;
    V2dBatch *b = v2d__draw_batch();
    if (!b) return;
    if (!s_shapes_custom) {
        ensure_solid(b);
        uint32_t color_word = v2d_batch_color_word(pack_color(color));
        for (int i = 0; i < segments; i++) {
            float nrx = rx * cs - ry * sn;
            float nry = ry * cs + rx * sn;
            v2d_batch_add_tri_color(b, center.x, center.y, center.x + rx, center.y + ry,
                                    center.x + nrx, center.y + nry, color_word);
            rx = nrx;
            ry = nry;
        }
        return;
    }
    for (int i = 0; i < segments; i++) {
        float nrx = rx * cs - ry * sn;
        float nry = ry * cs + rx * sn;
        emit_tri(b, center.x, center.y, center.x + rx, center.y + ry, center.x + nrx,
                 center.y + nry, color, color, color);
        rx = nrx;
        ry = nry;
    }
}

void DrawCircleV(Vector2 center, float radius, Color color)
{
    DrawCircleSector(center, radius, 0.0f, 360.0f, 36, color);
}

void DrawCircle(int centerX, int centerY, float radius, Color color)
{
    DrawCircleV((Vector2){ (float)centerX, (float)centerY }, radius, color);
}

void DrawCircleGradient(Vector2 center, float radius, Color inner, Color outer)
{
    V2dBatch *b = v2d__draw_batch();
    for (int i = 0; i < 360; i += 10) {
        float a0 = (float)i * DEG2RAD;
        float a1 = (float)(i + 10) * DEG2RAD;
        Vector2 p0 = { center.x + cosf(a0) * radius, center.y + sinf(a0) * radius };
        Vector2 p1 = { center.x + cosf(a1) * radius, center.y + sinf(a1) * radius };
        emit_tri(b, center.x, center.y, p1.x, p1.y, p0.x, p0.y, inner, outer, outer);
    }
}

void DrawCircleSectorLines(Vector2 center, float radius, float startAngle, float endAngle,
                           int segments, Color color)
{
    if (startAngle == endAngle || radius <= 0.0f) return;
    int showCaps = 1;
    normalize_ring_angles(&startAngle, &endAngle, &showCaps);
    segments = circle_segments(radius, startAngle, endAngle, segments);
    float step = (endAngle - startAngle) / (float)segments;
    float angle = startAngle;
    Vector2 prev = { center.x + cosf(angle * DEG2RAD) * radius,
                     center.y + sinf(angle * DEG2RAD) * radius };
    Vector2 first = prev;
    for (int i = 0; i < segments; i++) {
        float next = angle + step;
        Vector2 p = { center.x + cosf(next * DEG2RAD) * radius,
                      center.y + sinf(next * DEG2RAD) * radius };
        DrawLineV(prev, p, color);
        prev = p;
        angle = next;
    }
    if (showCaps) {
        DrawLineV(center, first, color);
        DrawLineV(center, prev, color);
    }
}

void DrawCircleSectorLinesEx(Vector2 center, float radius, float startAngle, float endAngle,
                             int segments, float thick, Color color)
{
    if (startAngle == endAngle || radius <= 0.0f) return;
    int showCaps = 1;
    normalize_arc_angles(&startAngle, &endAngle, &showCaps, thick >= 0.0f);

    segments = circle_segments(radius, startAngle, endAngle, segments);
    float span = endAngle - startAngle;
    float apothem = radius * cosf(DEG2RAD * (span / 2.0f) / (float)segments);
    float radiusThick = thick * (radius / apothem);
    float outer = radius;
    float inner = radius - radiusThick;

    if (thick >= 0.0f) {
        if (thick >= inner) {
            DrawCircleSector(center, radius, startAngle, endAngle, segments, color);
            return;
        }
    } else {
        float tmp = outer;
        outer = inner;
        inner = tmp;
    }

    V2dBatch *b = v2d__draw_batch();
    arc_band(b, center, inner, outer, startAngle, endAngle, segments, color);

    if (showCaps) {
        if (thick >= 0.0f) {
            for (int e = 0; e < 2; e++) {
                float angle = e == 0 ? startAngle : endAngle;
                float a = angle * DEG2RAD;
                float px = -sinf(a);
                float py = cosf(a);
                if (e == 1) {
                    px = -px;
                    py = -py;
                }
                Vector2 edge = polar_vec(center, inner, angle);
                V2dBatchVert v[4] = {
                    vert_xy_color(center.x, center.y, color),
                    vert_xy_color(edge.x, edge.y, color),
                    vert_xy_color(center.x + px * thick, center.y + py * thick, color),
                    vert_xy_color(edge.x + px * thick, edge.y + py * thick, color),
                };
                emit_quad4(b, v);
            }
        } else {
            float t = -thick;
            for (int e = 0; e < 2; e++) {
                float angle = e == 0 ? startAngle : endAngle;
                float a = angle * DEG2RAD;
                float px = -sinf(a);
                float py = cosf(a);
                if (e == 0) {
                    px = -px;
                    py = -py;
                }
                Vector2 edge = polar_vec(center, outer, angle);
                V2dBatchVert v[4] = {
                    vert_xy_color(center.x, center.y, color),
                    vert_xy_color(edge.x, edge.y, color),
                    vert_xy_color(center.x + px * t, center.y + py * t, color),
                    vert_xy_color(edge.x + px * t, edge.y + py * t, color),
                };
                emit_quad4(b, v);
            }
        }
    }
}

void DrawCircleLinesV(Vector2 center, float radius, Color color)
{
    Vector2 prev = { center.x + radius, center.y };
    for (int i = 10; i <= 360; i += 10) {
        Vector2 p = { center.x + cosf((float)i * DEG2RAD) * radius,
                      center.y + sinf((float)i * DEG2RAD) * radius };
        DrawLineV(prev, p, color);
        prev = p;
    }
}

void DrawCircleLines(int centerX, int centerY, float radius, Color color)
{
    DrawCircleLinesV((Vector2){ (float)centerX, (float)centerY }, radius, color);
}

void DrawCircleLinesEx(Vector2 center, float radius, float thick, Color color)
{
    DrawRing(center, radius - thick, radius, 0.0f, 360.0f, 36, color);
}

/* ---- ellipses ---- */

void DrawEllipseV(Vector2 center, float radiusH, float radiusV, Color color)
{
    V2dBatch *b = v2d__draw_batch();
    for (int i = 0; i < 360; i += 10) {
        float a0 = (float)i * DEG2RAD;
        float a1 = (float)(i + 10) * DEG2RAD;
        Vector2 p0 = { center.x + cosf(a0) * radiusH, center.y + sinf(a0) * radiusV };
        Vector2 p1 = { center.x + cosf(a1) * radiusH, center.y + sinf(a1) * radiusV };
        emit_tri(b, center.x, center.y, p1.x, p1.y, p0.x, p0.y, color, color, color);
    }
}

void DrawEllipse(int centerX, int centerY, float radiusH, float radiusV, Color color)
{
    DrawEllipseV((Vector2){ (float)centerX, (float)centerY }, radiusH, radiusV, color);
}

void DrawEllipseLinesV(Vector2 center, float radiusH, float radiusV, Color color)
{
    for (int i = 0; i < 360; i += 10) {
        float a0 = (float)i * DEG2RAD;
        float a1 = (float)(i + 10) * DEG2RAD;
        Vector2 p0 = { center.x + cosf(a0) * radiusH, center.y + sinf(a0) * radiusV };
        Vector2 p1 = { center.x + cosf(a1) * radiusH, center.y + sinf(a1) * radiusV };
        DrawLineV(p0, p1, color);
    }
}

void DrawEllipseLines(int centerX, int centerY, float radiusH, float radiusV, Color color)
{
    DrawEllipseLinesV((Vector2){ (float)centerX, (float)centerY }, radiusH, radiusV, color);
}

void DrawEllipseLinesEx(Vector2 center, float radiusH, float radiusV, float thick, Color color)
{
    float outerH = radiusH;
    float innerH = radiusH - thick;
    float outerV = radiusV;
    float innerV = radiusV - thick;

    if (thick >= 0.0f) {
        if (innerH <= 0.0f || innerV <= 0.0f) {
            DrawEllipseV(center, radiusH, radiusV, color);
            return;
        }
    } else {
        float tmp = outerH;
        outerH = innerH;
        innerH = tmp;
        tmp = outerV;
        outerV = innerV;
        innerV = tmp;
    }

    V2dBatch *b = v2d__draw_batch();
    for (int i = 0; i < 360; i += 10) {
        float a0 = (float)i * DEG2RAD;
        float a1 = (float)(i + 10) * DEG2RAD;
        Vector2 i0 = { center.x + cosf(a0) * innerH, center.y + sinf(a0) * innerV };
        Vector2 i1 = { center.x + cosf(a1) * innerH, center.y + sinf(a1) * innerV };
        Vector2 o0 = { center.x + cosf(a0) * outerH, center.y + sinf(a0) * outerV };
        Vector2 o1 = { center.x + cosf(a1) * outerH, center.y + sinf(a1) * outerV };
        V2dBatchVert v[4] = {
            vert_xy_color(i0.x, i0.y, color),
            vert_xy_color(i1.x, i1.y, color),
            vert_xy_color(o0.x, o0.y, color),
            vert_xy_color(o1.x, o1.y, color),
        };
        emit_quad4(b, v);
    }
}

/* ---- rings ---- */

void DrawRing(Vector2 center, float innerRadius, float outerRadius, float startAngle,
              float endAngle, int segments, Color color)
{
    if (startAngle == endAngle) return;
    if (outerRadius < innerRadius) {
        float tmp = outerRadius;
        outerRadius = innerRadius;
        innerRadius = tmp;
    }
    if (outerRadius <= 0.0f) return;
    normalize_ring_angles(&startAngle, &endAngle, NULL);
    segments = circle_segments(outerRadius, startAngle, endAngle, segments);
    float step = (endAngle - startAngle) / (float)segments;
    float angle = startAngle;
    V2dBatch *b = v2d__draw_batch();
    for (int i = 0; i < segments; i++) {
        float next = angle + step;
        float a0 = angle * DEG2RAD;
        float a1 = next * DEG2RAD;
        Vector2 o0 = { center.x + cosf(a0) * outerRadius, center.y + sinf(a0) * outerRadius };
        Vector2 o1 = { center.x + cosf(a1) * outerRadius, center.y + sinf(a1) * outerRadius };
        Vector2 i0 = { center.x + cosf(a0) * innerRadius, center.y + sinf(a0) * innerRadius };
        Vector2 i1 = { center.x + cosf(a1) * innerRadius, center.y + sinf(a1) * innerRadius };
        V2dBatchVert v[4] = {
            vert_xy_color(o0.x, o0.y, color),
            vert_xy_color(o1.x, o1.y, color),
            vert_xy_color(i0.x, i0.y, color),
            vert_xy_color(i1.x, i1.y, color),
        };
        emit_quad4(b, v);
        angle = next;
    }
}

void DrawRingLines(Vector2 center, float innerRadius, float outerRadius, float startAngle,
                   float endAngle, int segments, Color color)
{
    if (startAngle == endAngle) return;
    if (outerRadius < innerRadius) {
        float tmp = outerRadius;
        outerRadius = innerRadius;
        innerRadius = tmp;
    }
    if (outerRadius <= 0.0f) return;
    int showCaps = 1;
    normalize_ring_angles(&startAngle, &endAngle, &showCaps);
    segments = circle_segments(outerRadius, startAngle, endAngle, segments);
    if (innerRadius <= 0.0f) {
        DrawCircleSectorLines(center, outerRadius, startAngle, endAngle, segments, color);
        return;
    }
    float step = (endAngle - startAngle) / (float)segments;
    float angle = startAngle;
    Vector2 prevOuter = { center.x + cosf(angle * DEG2RAD) * outerRadius,
                          center.y + sinf(angle * DEG2RAD) * outerRadius };
    Vector2 prevInner = { center.x + cosf(angle * DEG2RAD) * innerRadius,
                          center.y + sinf(angle * DEG2RAD) * innerRadius };
    Vector2 firstOuter = prevOuter;
    Vector2 firstInner = prevInner;
    for (int i = 0; i < segments; i++) {
        float next = angle + step;
        float a = next * DEG2RAD;
        Vector2 o = { center.x + cosf(a) * outerRadius, center.y + sinf(a) * outerRadius };
        Vector2 in = { center.x + cosf(a) * innerRadius, center.y + sinf(a) * innerRadius };
        DrawLineV(prevOuter, o, color);
        DrawLineV(prevInner, in, color);
        prevOuter = o;
        prevInner = in;
        angle = next;
    }
    if (showCaps) {
        DrawLineV(firstOuter, firstInner, color);
        DrawLineV(prevOuter, prevInner, color);
    }
}

void DrawRingLinesEx(Vector2 center, float innerRadius, float outerRadius, float startAngle,
                     float endAngle, int segments, float thick, Color color)
{
    if (startAngle == endAngle) return;
    if (outerRadius < innerRadius) {
        float tmp = outerRadius;
        outerRadius = innerRadius;
        innerRadius = tmp;
    }
    if (outerRadius <= 0.0f) return;

    int showCaps = 1;
    normalize_arc_angles(&startAngle, &endAngle, &showCaps, thick >= 0.0f);

    segments = circle_segments(outerRadius, startAngle, endAngle, segments);
    float span = endAngle - startAngle;
    float apothem = outerRadius * cosf(DEG2RAD * (span / 2.0f) / (float)segments);
    float radiusThick = thick * (outerRadius / apothem);

    float innerInner, outerInner, innerOuter, outerOuter;
    if (thick >= 0.0f) {
        if (innerRadius < 0.0f) innerRadius = 0.0f;
        if (radiusThick > (outerRadius - innerRadius) / 2.0f) {
            DrawRing(center, innerRadius, outerRadius, startAngle, endAngle, segments, color);
            return;
        }
        innerInner = innerRadius;
        outerInner = innerRadius + radiusThick;
        outerOuter = outerRadius;
        innerOuter = outerRadius - radiusThick;
    } else {
        if (innerRadius <= 0.0f) {
            DrawCircleSectorLinesEx(center, outerRadius, startAngle, endAngle, segments, thick, color);
            return;
        }
        outerInner = innerRadius;
        innerInner = outerInner + radiusThick;
        if (innerInner < 0.0f) innerInner = 0.0f;
        innerOuter = outerRadius;
        outerOuter = innerOuter - radiusThick;
    }

    V2dBatch *b = v2d__draw_batch();
    arc_band(b, center, innerInner, outerInner, startAngle, endAngle, segments, color);
    arc_band(b, center, innerOuter, outerOuter, startAngle, endAngle, segments, color);

    if (showCaps) {
        float t = thick >= 0.0f ? thick : -thick;
        float half = span / 2.0f;
        if (thick >= 0.0f) {
            /* Caps close the gap between the inner and outer stroke bands, inside the arc. */
            cap_quad(b, center, outerInner, innerOuter, startAngle, 1, t, half, color);
            cap_quad(b, center, outerInner, innerOuter, endAngle, -1, t, half, color);
        } else {
            /* Caps sit outside the arc and connect the inner and outer stroke bands. */
            cap_quad(b, center, innerInner, outerOuter, startAngle, -1, t, half, color);
            cap_quad(b, center, innerInner, outerOuter, endAngle, 1, t, half, color);
        }
    }
}
