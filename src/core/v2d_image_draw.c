#include "raylib.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int draw_format_ok(int format)
{
    switch (format) {
    case PIXELFORMAT_UNCOMPRESSED_GRAYSCALE:
    case PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:
    case PIXELFORMAT_UNCOMPRESSED_R5G6B5:
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8:
    case PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:
    case PIXELFORMAT_UNCOMPRESSED_R4G4B4A4:
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8A8:
        return 1;
    default:
        return 0;
    }
}

static unsigned char *draw_pixel_ptr(Image *img, int x, int y)
{
    int bpp = GetPixelDataSize(1, 1, img->format);
    return (unsigned char *)img->data + ((size_t)y * (size_t)img->width + (size_t)x) * (size_t)bpp;
}

static void draw_pixel(Image *dst, int x, int y, Color color)
{
    if (!dst || !dst->data || !draw_format_ok(dst->format)) return;
    if (x < 0 || x >= dst->width || y < 0 || y >= dst->height) return;
    SetPixelColor(draw_pixel_ptr(dst, x, y), color, dst->format);
}

static Color draw_get(Image img, int x, int y)
{
    return GetPixelColor(draw_pixel_ptr(&img, x, y), img.format);
}

void ImageDrawPixel(Image *dst, int posX, int posY, Color color)
{
    draw_pixel(dst, posX, posY, color);
}

void ImageDrawPixelV(Image *dst, Vector2 position, Color color)
{
    draw_pixel(dst, (int)position.x, (int)position.y, color);
}

void ImageDrawLine(Image *dst, int startPosX, int startPosY, int endPosX, int endPosY, Color color)
{
    if (!dst || !dst->data || !draw_format_ok(dst->format)) return;
    int x0 = startPosX, y0 = startPosY;
    int x1 = endPosX, y1 = endPosY;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        draw_pixel(dst, x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void ImageDrawLineV(Image *dst, Vector2 start, Vector2 end, Color color)
{
    ImageDrawLine(dst, (int)start.x, (int)start.y, (int)end.x, (int)end.y, color);
}

void ImageDrawLineEx(Image *dst, Vector2 start, Vector2 end, int thick, Color color)
{
    if (!dst || !dst->data || !draw_format_ok(dst->format) || thick <= 0) return;
    float dx = end.x - start.x;
    float dy = end.y - start.y;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-4f) {
        int r = thick / 2;
        for (int y = -r; y <= r; y++)
            for (int x = -r; x <= r; x++) draw_pixel(dst, (int)start.x + x, (int)start.y + y, color);
        return;
    }
    float half = (float)thick * 0.5f;
    int minx = (int)floorf(fminf(start.x, end.x) - half) - 1;
    int maxx = (int)ceilf(fmaxf(start.x, end.x) + half) + 1;
    int miny = (int)floorf(fminf(start.y, end.y) - half) - 1;
    int maxy = (int)ceilf(fmaxf(start.y, end.y) + half) + 1;
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            float px = (float)x - start.x;
            float py = (float)y - start.y;
            float t = (px * dx + py * dy) / (len * len);
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            float cx = px - t * dx;
            float cy = py - t * dy;
            if (sqrtf(cx * cx + cy * cy) <= half + 0.25f) draw_pixel(dst, x, y, color);
        }
    }
}

void ImageDrawLineStrip(Image *dst, const Vector2 *points, int pointCount, Color color)
{
    if (!points || pointCount < 2) return;
    for (int i = 0; i < pointCount - 1; i++) {
        ImageDrawLineV(dst, points[i], points[i + 1], color);
    }
}

void ImageDrawRectangle(Image *dst, int posX, int posY, int width, int height, Color color)
{
    if (!dst || !dst->data || !draw_format_ok(dst->format)) return;
    if (width <= 0 || height <= 0) return;
    for (int y = posY; y < posY + height; y++) {
        for (int x = posX; x < posX + width; x++) draw_pixel(dst, x, y, color);
    }
}

void ImageDrawRectangleV(Image *dst, Vector2 position, Vector2 size, Color color)
{
    ImageDrawRectangle(dst, (int)position.x, (int)position.y, (int)size.x, (int)size.y, color);
}

void ImageDrawRectangleRec(Image *dst, Rectangle rec, Color color)
{
    ImageDrawRectangle(dst, (int)rec.x, (int)rec.y, (int)rec.width, (int)rec.height, color);
}

static int point_in_quad(float px, float py, const Vector2 q[4])
{
    /* Convex quad in TL,TR,BR,BL order. */
    for (int i = 0; i < 4; i++) {
        Vector2 a = q[i];
        Vector2 b = q[(i + 1) % 4];
        float cross = (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x);
        if (cross < -1e-4f) return 0;
    }
    return 1;
}

void ImageDrawRectanglePro(Image *dst, Rectangle rec, Vector2 origin, float rotation, Color color)
{
    if (!dst || !dst->data || rec.width <= 0.0f || rec.height <= 0.0f) return;
    float c = cosf(rotation * DEG2RAD);
    float s = sinf(rotation * DEG2RAD);
    float x = rec.x, y = rec.y;
    float dx = -origin.x, dy = -origin.y;
    Vector2 q[4] = {
        { x + dx * c - dy * s, y + dx * s + dy * c },
        { x + (dx + rec.width) * c - dy * s, y + (dx + rec.width) * s + dy * c },
        { x + (dx + rec.width) * c - (dy + rec.height) * s,
          y + (dx + rec.width) * s + (dy + rec.height) * c },
        { x + dx * c - (dy + rec.height) * s, y + dx * s + (dy + rec.height) * c },
    };
    float minx = q[0].x, maxx = q[0].x, miny = q[0].y, maxy = q[0].y;
    for (int i = 1; i < 4; i++) {
        if (q[i].x < minx) minx = q[i].x;
        if (q[i].x > maxx) maxx = q[i].x;
        if (q[i].y < miny) miny = q[i].y;
        if (q[i].y > maxy) maxy = q[i].y;
    }
    for (int py = (int)floorf(miny); py <= (int)ceilf(maxy); py++) {
        for (int px = (int)floorf(minx); px <= (int)ceilf(maxx); px++) {
            if (point_in_quad((float)px + 0.5f, (float)py + 0.5f, q)) draw_pixel(dst, px, py, color);
        }
    }
}

void ImageDrawRectangleLines(Image *dst, int posX, int posY, int width, int height, Color color)
{
    if (width <= 0 || height <= 0) return;
    ImageDrawLine(dst, posX, posY, posX + width - 1, posY, color);
    ImageDrawLine(dst, posX, posY + height - 1, posX + width - 1, posY + height - 1, color);
    ImageDrawLine(dst, posX, posY, posX, posY + height - 1, color);
    ImageDrawLine(dst, posX + width - 1, posY, posX + width - 1, posY + height - 1, color);
}

void ImageDrawRectangleLinesEx(Image *dst, Rectangle rec, int thick, Color color)
{
    if (thick <= 0) return;
    int x = (int)rec.x, y = (int)rec.y, w = (int)rec.width, h = (int)rec.height;
    ImageDrawRectangle(dst, x, y, w, thick, color);
    ImageDrawRectangle(dst, x, y + h - thick, w, thick, color);
    ImageDrawRectangle(dst, x, y, thick, h, color);
    ImageDrawRectangle(dst, x + w - thick, y, thick, h, color);
}

void ImageDrawRectangleGradientEx(Image *dst, Rectangle rec, Color col1, Color col2, Color col3,
                                  Color col4)
{
    if (!dst || !dst->data || rec.width <= 0.0f || rec.height <= 0.0f) return;
    /* col1 TL, col2 BL, col3 BR, col4 TR (counter-clockwise order). */
    for (int y = (int)rec.y; y < (int)(rec.y + rec.height); y++) {
        float ty = ((float)y - rec.y) / fmaxf(1.0f, rec.height - 1.0f);
        for (int x = (int)rec.x; x < (int)(rec.x + rec.width); x++) {
            float tx = ((float)x - rec.x) / fmaxf(1.0f, rec.width - 1.0f);
            Color l = col1;
            Color r = col4;
            l.r = (unsigned char)(col1.r * (1.0f - ty) + col2.r * ty);
            l.g = (unsigned char)(col1.g * (1.0f - ty) + col2.g * ty);
            l.b = (unsigned char)(col1.b * (1.0f - ty) + col2.b * ty);
            l.a = (unsigned char)(col1.a * (1.0f - ty) + col2.a * ty);
            r.r = (unsigned char)(col4.r * (1.0f - ty) + col3.r * ty);
            r.g = (unsigned char)(col4.g * (1.0f - ty) + col3.g * ty);
            r.b = (unsigned char)(col4.b * (1.0f - ty) + col3.b * ty);
            r.a = (unsigned char)(col4.a * (1.0f - ty) + col3.a * ty);
            Color c;
            c.r = (unsigned char)(l.r * (1.0f - tx) + r.r * tx);
            c.g = (unsigned char)(l.g * (1.0f - tx) + r.g * tx);
            c.b = (unsigned char)(l.b * (1.0f - tx) + r.b * tx);
            c.a = (unsigned char)(l.a * (1.0f - tx) + r.a * tx);
            draw_pixel(dst, x, y, c);
        }
    }
}

void ImageDrawCircle(Image *dst, int centerX, int centerY, int radius, Color color)
{
    ImageDrawCircleV(dst, (Vector2){ (float)centerX, (float)centerY }, radius, color);
}

void ImageDrawCircleV(Image *dst, Vector2 center, int radius, Color color)
{
    if (!dst || !dst->data || radius < 0) return;
    float r2 = (float)radius * (float)radius;
    for (int y = (int)floorf(center.y - radius); y <= (int)ceilf(center.y + radius); y++) {
        for (int x = (int)floorf(center.x - radius); x <= (int)ceilf(center.x + radius); x++) {
            float dx = (float)x - center.x;
            float dy = (float)y - center.y;
            if (dx * dx + dy * dy <= r2 + 0.5f) draw_pixel(dst, x, y, color);
        }
    }
}

void ImageDrawCircleLines(Image *dst, int centerX, int centerY, int radius, Color color)
{
    ImageDrawCircleLinesV(dst, (Vector2){ (float)centerX, (float)centerY }, radius, color);
}

void ImageDrawCircleLinesV(Image *dst, Vector2 center, int radius, Color color)
{
    if (!dst || !dst->data || radius < 0) return;
    float r2 = (float)radius * (float)radius;
    float inner = (float)(radius - 1) * (float)(radius - 1);
    for (int y = (int)floorf(center.y - radius); y <= (int)ceilf(center.y + radius); y++) {
        for (int x = (int)floorf(center.x - radius); x <= (int)ceilf(center.x + radius); x++) {
            float dx = (float)x - center.x;
            float dy = (float)y - center.y;
            float d2 = dx * dx + dy * dy;
            if (d2 <= r2 + 0.5f && d2 >= inner) draw_pixel(dst, x, y, color);
        }
    }
}

void ImageDrawCircleGradient(Image *dst, Vector2 center, float radius, Color inner, Color outer)
{
    if (!dst || !dst->data || radius <= 0.0f) return;
    for (int y = (int)floorf(center.y - radius); y <= (int)ceilf(center.y + radius); y++) {
        for (int x = (int)floorf(center.x - radius); x <= (int)ceilf(center.x + radius); x++) {
            float dx = (float)x - center.x;
            float dy = (float)y - center.y;
            float d = sqrtf(dx * dx + dy * dy);
            if (d <= radius) {
                float f = d / radius;
                Color c;
                c.r = (unsigned char)(outer.r * f + inner.r * (1.0f - f));
                c.g = (unsigned char)(outer.g * f + inner.g * (1.0f - f));
                c.b = (unsigned char)(outer.b * f + inner.b * (1.0f - f));
                c.a = (unsigned char)(outer.a * f + inner.a * (1.0f - f));
                draw_pixel(dst, x, y, c);
            }
        }
    }
}

static float edge_fn(Vector2 a, Vector2 b, Vector2 p)
{
    return (p.x - a.x) * (b.y - a.y) - (p.y - a.y) * (b.x - a.x);
}

void ImageDrawTriangle(Image *dst, Vector2 v1, Vector2 v2, Vector2 v3, Color color)
{
    if (!dst || !dst->data) return;
    float minx = fminf(v1.x, fminf(v2.x, v3.x));
    float maxx = fmaxf(v1.x, fmaxf(v2.x, v3.x));
    float miny = fminf(v1.y, fminf(v2.y, v3.y));
    float maxy = fmaxf(v1.y, fmaxf(v2.y, v3.y));
    for (int y = (int)floorf(miny); y <= (int)ceilf(maxy); y++) {
        for (int x = (int)floorf(minx); x <= (int)ceilf(maxx); x++) {
            Vector2 p = { (float)x + 0.5f, (float)y + 0.5f };
            float w0 = edge_fn(v2, v3, p);
            float w1 = edge_fn(v3, v1, p);
            float w2 = edge_fn(v1, v2, p);
            if ((w0 >= 0 && w1 >= 0 && w2 >= 0) || (w0 <= 0 && w1 <= 0 && w2 <= 0))
                draw_pixel(dst, x, y, color);
        }
    }
}

void ImageDrawTriangleLines(Image *dst, Vector2 v1, Vector2 v2, Vector2 v3, Color color)
{
    ImageDrawLineV(dst, v1, v2, color);
    ImageDrawLineV(dst, v2, v3, color);
    ImageDrawLineV(dst, v3, v1, color);
}

void ImageDrawTriangleFan(Image *dst, const Vector2 *points, int pointCount, Color color)
{
    if (!points || pointCount < 3) return;
    for (int i = 1; i < pointCount - 1; i++) {
        ImageDrawTriangle(dst, points[0], points[i], points[i + 1], color);
    }
}

void ImageDrawTriangleStrip(Image *dst, const Vector2 *points, int pointCount, Color color)
{
    if (!points || pointCount < 3) return;
    for (int i = 0; i < pointCount - 2; i++) {
        if ((i & 1) == 0) ImageDrawTriangle(dst, points[i], points[i + 1], points[i + 2], color);
        else ImageDrawTriangle(dst, points[i + 1], points[i], points[i + 2], color);
    }
}

void ImageDrawTriangleGradient(Image *dst, Vector2 v1, Vector2 v2, Vector2 v3, Color c1, Color c2,
                               Color c3)
{
    if (!dst || !dst->data) return;
    float minx = fminf(v1.x, fminf(v2.x, v3.x));
    float maxx = fmaxf(v1.x, fmaxf(v2.x, v3.x));
    float miny = fminf(v1.y, fminf(v2.y, v3.y));
    float maxy = fmaxf(v1.y, fmaxf(v2.y, v3.y));
    float area = edge_fn(v1, v2, v3);
    if (fabsf(area) < 1e-6f) return;
    for (int y = (int)floorf(miny); y <= (int)ceilf(maxy); y++) {
        for (int x = (int)floorf(minx); x <= (int)ceilf(maxx); x++) {
            Vector2 p = { (float)x + 0.5f, (float)y + 0.5f };
            float w0 = edge_fn(v2, v3, p) / area;
            float w1 = edge_fn(v3, v1, p) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                Color c;
                c.r = (unsigned char)(c1.r * w0 + c2.r * w1 + c3.r * w2);
                c.g = (unsigned char)(c1.g * w0 + c2.g * w1 + c3.g * w2);
                c.b = (unsigned char)(c1.b * w0 + c2.b * w1 + c3.b * w2);
                c.a = (unsigned char)(c1.a * w0 + c2.a * w1 + c3.a * w2);
                draw_pixel(dst, x, y, c);
            }
        }
    }
}

static Color tint_blend(Color src, Color tint, Color dst)
{
    src.r = (unsigned char)(((int)src.r * (int)tint.r) / 255);
    src.g = (unsigned char)(((int)src.g * (int)tint.g) / 255);
    src.b = (unsigned char)(((int)src.b * (int)tint.b) / 255);
    src.a = (unsigned char)(((int)src.a * (int)tint.a) / 255);
    return ColorAlphaBlend(dst, src, WHITE);
}

void ImageDrawImage(Image *dst, Image src, int posX, int posY, Color tint)
{
    if (!dst || !dst->data || !src.data) return;
    Image srcCopy = src;
    for (int y = 0; y < src.height; y++) {
        for (int x = 0; x < src.width; x++) {
            int dx = posX + x;
            int dy = posY + y;
            if (dx < 0 || dx >= dst->width || dy < 0 || dy >= dst->height) continue;
            Color s = draw_get(srcCopy, x, y);
            Color d = draw_get(*dst, dx, dy);
            SetPixelColor(draw_pixel_ptr(dst, dx, dy), tint_blend(s, tint, d), dst->format);
        }
    }
}

void ImageDrawImageRec(Image *dst, Image src, Rectangle srcRec, Vector2 position, Color tint)
{
    if (!dst || !dst->data || !src.data) return;
    int sx = (int)srcRec.x;
    int sy = (int)srcRec.y;
    int sw = (int)srcRec.width;
    int sh = (int)srcRec.height;
    if (sx < 0) {
        sw += sx;
        sx = 0;
    }
    if (sy < 0) {
        sh += sy;
        sy = 0;
    }
    if (sx + sw > src.width) sw = src.width - sx;
    if (sy + sh > src.height) sh = src.height - sy;
    if (sw <= 0 || sh <= 0) return;
    Image copy = src;
    for (int y = 0; y < sh; y++) {
        for (int x = 0; x < sw; x++) {
            int dx = (int)position.x + x;
            int dy = (int)position.y + y;
            if (dx < 0 || dx >= dst->width || dy < 0 || dy >= dst->height) continue;
            Color s = draw_get(copy, sx + x, sy + y);
            Color d = draw_get(*dst, dx, dy);
            SetPixelColor(draw_pixel_ptr(dst, dx, dy), tint_blend(s, tint, d), dst->format);
        }
    }
}

void ImageDrawImagePro(Image *dst, Image src, Rectangle srcRec, Rectangle dstRec, Vector2 origin,
                       float rotation, Color tint)
{
    if (!dst || !dst->data || !src.data || dstRec.width <= 0.0f || dstRec.height <= 0.0f) return;
    if (srcRec.width <= 0.0f || srcRec.height <= 0.0f) return;
    float c = cosf(rotation * DEG2RAD);
    float s = sinf(rotation * DEG2RAD);
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < 4; i++) {
        float lx = (i & 1) ? dstRec.width : 0.0f;
        float ly = (i & 2) ? dstRec.height : 0.0f;
        float dx = lx - origin.x;
        float dy = ly - origin.y;
        float wx = dstRec.x + dx * c - dy * s;
        float wy = dstRec.y + dx * s + dy * c;
        if (wx < minx) minx = wx;
        if (wx > maxx) maxx = wx;
        if (wy < miny) miny = wy;
        if (wy > maxy) maxy = wy;
    }
    Image srcCopy = src;
    for (int py = (int)floorf(miny); py <= (int)ceilf(maxy); py++) {
        for (int px = (int)floorf(minx); px <= (int)ceilf(maxx); px++) {
            if (px < 0 || px >= dst->width || py < 0 || py >= dst->height) continue;
            float wx = (float)px + 0.5f - dstRec.x;
            float wy = (float)py + 0.5f - dstRec.y;
            float lx = wx * c + wy * s + origin.x;
            float ly = -wx * s + wy * c + origin.y;
            if (lx < 0.0f || lx >= dstRec.width || ly < 0.0f || ly >= dstRec.height) continue;
            float u = srcRec.x + lx / dstRec.width * srcRec.width;
            float v = srcRec.y + ly / dstRec.height * srcRec.height;
            int sx = (int)u;
            int sy = (int)v;
            if (sx < 0 || sx >= src.width || sy < 0 || sy >= src.height) continue;
            Color col = draw_get(srcCopy, sx, sy);
            Color d = draw_get(*dst, px, py);
            SetPixelColor(draw_pixel_ptr(dst, px, py), tint_blend(col, tint, d), dst->format);
        }
    }
}

void ImageDrawImageEx(Image *dst, Image src, Vector2 position, float rotation, float scale,
                      Color tint)
{
    if (scale <= 0.0f) scale = 1.0f;
    Rectangle srcRec = { 0.0f, 0.0f, (float)src.width, (float)src.height };
    Rectangle dstRec = { position.x, position.y, (float)src.width * scale,
                         (float)src.height * scale };
    ImageDrawImagePro(dst, src, srcRec, dstRec, (Vector2){ 0.0f, 0.0f }, rotation, tint);
}
