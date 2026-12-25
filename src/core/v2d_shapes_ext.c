#include "raylib.h"

#include <math.h>

#define SPLINE_SEGMENT_DIVISIONS 24
#define SMOOTH_CIRCLE_ERROR_RATE 0.5f

static Vector2 spline_linear(Vector2 a, Vector2 b, float t)
{
    return (Vector2){ a.x * (1.0f - t) + b.x * t, a.y * (1.0f - t) + b.y * t };
}

static Vector2 spline_basis(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float t)
{
    float ax = (-p1.x + 3 * p2.x - 3 * p3.x + p4.x) / 6.0f;
    float ay = (-p1.y + 3 * p2.y - 3 * p3.y + p4.y) / 6.0f;
    float bx = (3 * p1.x - 6 * p2.x + 3 * p3.x) / 6.0f;
    float by = (3 * p1.y - 6 * p2.y + 3 * p3.y) / 6.0f;
    float cx = (-3 * p1.x + 3 * p3.x) / 6.0f;
    float cy = (-3 * p1.y + 3 * p3.y) / 6.0f;
    float dx = (p1.x + 4 * p2.x + p3.x) / 6.0f;
    float dy = (p1.y + 4 * p2.y + p3.y) / 6.0f;
    return (Vector2){ dx + t * (cx + t * (bx + t * ax)), dy + t * (cy + t * (by + t * ay)) };
}

static Vector2 spline_catmull(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float t)
{
    float q0 = (-1.0f * t * t * t) + (2.0f * t * t) + (-1.0f * t);
    float q1 = (3.0f * t * t * t) + (-5.0f * t * t) + 2.0f;
    float q2 = (-3.0f * t * t * t) + (4.0f * t * t) + t;
    float q3 = t * t * t - t * t;
    return (Vector2){ 0.5f * (p1.x * q0 + p2.x * q1 + p3.x * q2 + p4.x * q3),
                      0.5f * (p1.y * q0 + p2.y * q1 + p3.y * q2 + p4.y * q3) };
}

Vector2 GetSplinePointLinear(Vector2 startPos, Vector2 endPos, float t)
{
    return spline_linear(startPos, endPos, t);
}

Vector2 GetSplinePointBasis(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float t)
{
    return spline_basis(p1, p2, p3, p4, t);
}

Vector2 GetSplinePointCatmullRom(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float t)
{
    return spline_catmull(p1, p2, p3, p4, t);
}

Vector2 GetSplinePointBezierQuadratic(Vector2 p1, Vector2 c2, Vector2 p3, float t)
{
    float a = (1.0f - t) * (1.0f - t);
    float b = 2.0f * (1.0f - t) * t;
    float c = t * t;
    return (Vector2){ a * p1.x + b * c2.x + c * p3.x, a * p1.y + b * c2.y + c * p3.y };
}

Vector2 GetSplinePointBezierCubic(Vector2 p1, Vector2 c2, Vector2 c3, Vector2 p4, float t)
{
    float u = 1.0f - t;
    float a = u * u * u;
    float b = 3.0f * u * u * t;
    float c = 3.0f * u * t * t;
    float d = t * t * t;
    return (Vector2){ a * p1.x + b * c2.x + c * c3.x + d * p4.x,
                      a * p1.y + b * c2.y + c * c3.y + d * p4.y };
}

static Vector2 bezier_step(Vector2 startPos, Vector2 endPos, int i)
{
    float t = (float)i / (float)SPLINE_SEGMENT_DIVISIONS;
    float u = 1.0f - t;
    float s = u * u * u * (1.0f + 3.0f * t) + t * t * t * (4.0f - 3.0f * t);
    return (Vector2){ startPos.x + (endPos.x - startPos.x) * t,
                      startPos.y + (endPos.y - startPos.y) * s };
}

static void spline_draw_sampled(const Vector2 *pts, int count, float thick, Color color)
{
    if (!pts || count < 2 || thick <= 0.0f) return;
    for (int i = 1; i < count; i++) DrawLineEx(pts[i - 1], pts[i], thick, color);
    if (thick > 1.0f) {
        DrawCircleV(pts[0], thick * 0.5f, color);
        DrawCircleV(pts[count - 1], thick * 0.5f, color);
    }
}

void DrawLineBezier(Vector2 startPos, Vector2 endPos, float thick, Color color)
{
    if (thick <= 0.0f) return;
    Vector2 pts[SPLINE_SEGMENT_DIVISIONS + 1];
    for (int i = 0; i <= SPLINE_SEGMENT_DIVISIONS; i++) pts[i] = bezier_step(startPos, endPos, i);
    spline_draw_sampled(pts, SPLINE_SEGMENT_DIVISIONS + 1, thick, color);
}

void DrawLineDashed(Vector2 startPos, Vector2 endPos, int dashSize, int spaceSize, Color color)
{
    float dx = endPos.x - startPos.x;
    float dy = endPos.y - startPos.y;
    float lineLength = sqrtf(dx * dx + dy * dy);
    if ((lineLength < (float)(dashSize + spaceSize)) || dashSize <= 0) {
        DrawLineV(startPos, endPos, color);
        return;
    }
    float inv = 1.0f / lineLength;
    float dirX = dx * inv;
    float dirY = dy * inv;
    Vector2 current = startPos;
    float traveled = 0.0f;
    while (traveled < lineLength) {
        float dashEndDist = traveled + (float)dashSize;
        if (dashEndDist > lineLength) dashEndDist = lineLength;
        Vector2 dashEnd = { startPos.x + dashEndDist * dirX, startPos.y + dashEndDist * dirY };
        DrawLineV(current, dashEnd, color);
        traveled = dashEndDist + (float)spaceSize;
        current.x = startPos.x + traveled * dirX;
        current.y = startPos.y + traveled * dirY;
    }
}

static float rounded_radius(Rectangle rec, float roundness)
{
    if (roundness <= 0.0f) return 0.0f;
    if (roundness >= 1.0f) roundness = 1.0f;
    return (rec.width > rec.height) ? (rec.height * roundness) * 0.5f
                                    : (rec.width * roundness) * 0.5f;
}

static int rounded_segments(float radius, int segments)
{
    if (segments >= 1 || radius <= 0.0f) return segments < 1 ? 4 : segments;
    float t = 1.0f - SMOOTH_CIRCLE_ERROR_RATE / radius;
    float th = acosf(2.0f * t * t - 1.0f);
    if (th <= 1e-5f) return 4;
    segments = (int)ceilf((2.0f * PI / th) / 4.0f);
    if (segments <= 0) segments = 4;
    return segments;
}

static void rounded_band(Rectangle rec, float radius, float inner, float thick, int segments,
                         Color color)
{
    (void)thick;
    if (radius <= 0.0f) return;
    float stepLength = 90.0f / (float)segments;
    float x0 = rec.x + radius;
    float x1 = (rec.x + rec.width) - radius;
    float x2 = rec.x + rec.width;
    float x3 = rec.x;
    float y0 = rec.y;
    float y1 = rec.y + radius;
    float y2 = (rec.y + rec.height) - radius;
    float y3 = rec.y + rec.height;
    Vector2 centers[4] = {
        { x0, y1 }, { x1, y1 }, { x1, y2 }, { x0, y2 }
    };
    const float angles[4] = { 180.0f, 270.0f, 0.0f, 90.0f };
    for (int k = 0; k < 4; k++) {
        float angle = angles[k];
        for (int i = 0; i < segments; i++) {
            float a0 = angle * DEG2RAD;
            float a1 = (angle + stepLength) * DEG2RAD;
            Vector2 c = centers[k];
            Vector2 o0 = { c.x + cosf(a0) * radius, c.y + sinf(a0) * radius };
            Vector2 o1 = { c.x + cosf(a1) * radius, c.y + sinf(a1) * radius };
            Vector2 i0 = { c.x + cosf(a0) * inner, c.y + sinf(a0) * inner };
            Vector2 i1 = { c.x + cosf(a1) * inner, c.y + sinf(a1) * inner };
            if (inner <= 0.0f) {
                DrawTriangle(c, o0, o1, color);
            } else {
                DrawTriangle(i0, o0, o1, color);
                DrawTriangle(i0, o1, i1, color);
            }
            angle += stepLength;
        }
    }
    float inner_y0 = y1 - inner;
    float inner_y1 = y2 + inner;
    DrawRectangleRec((Rectangle){ x0, y1, x1 - x0, y2 - y1 }, color);
    DrawRectangleRec((Rectangle){ x0, y0, x1 - x0, inner_y0 - y0 }, color);
    DrawRectangleRec((Rectangle){ x0, inner_y1, x1 - x0, y3 - inner_y1 }, color);
    DrawRectangleRec((Rectangle){ x3, y1, x0 - x3, y2 - y1 }, color);
    DrawRectangleRec((Rectangle){ x1, y1, x2 - x1, y2 - y1 }, color);
}

void DrawRectangleRounded(Rectangle rec, float roundness, int segments, Color color)
{
    if (roundness <= 0.0f) {
        DrawRectangleRec(rec, color);
        return;
    }
    float radius = rounded_radius(rec, roundness);
    if (radius <= 0.0f) return;
    segments = rounded_segments(radius, segments);
    rounded_band(rec, radius, 0.0f, 0.0f, segments, color);
}

void DrawRectangleRoundedLines(Rectangle rec, float roundness, int segments, Color color)
{
    if (roundness <= 0.0f) {
        DrawRectangleLinesEx(rec, 1.0f, color);
        return;
    }
    float radius = rounded_radius(rec, roundness);
    if (radius <= 0.0f) return;
    segments = rounded_segments(radius, segments);
    float stepLength = 90.0f / (float)segments;
    float x0 = rec.x + radius + 0.5f;
    float x1 = (rec.x + rec.width) - radius - 0.5f;
    float x2 = (rec.x + rec.width) - 0.5f;
    float x3 = rec.x + 0.5f;
    float y0 = rec.y + 0.5f;
    float y1 = rec.y + radius + 0.5f;
    float y2 = (rec.y + rec.height) - radius - 0.5f;
    float y3 = (rec.y + rec.height) - 0.5f;
    Vector2 points[8] = {
        { x0, y0 }, { x1, y0 }, { x2, y1 }, { x2, y2 },
        { x1, y3 }, { x0, y3 }, { x3, y2 }, { x3, y1 },
    };
    Vector2 centers[4] = { { x0, y1 }, { x1, y1 }, { x1, y2 }, { x0, y2 } };
    const float angles[4] = { 180.0f, 270.0f, 0.0f, 90.0f };
    for (int k = 0; k < 4; k++) {
        float angle = angles[k];
        for (int i = 0; i < segments; i++) {
            float a0 = angle * DEG2RAD;
            float a1 = (angle + stepLength) * DEG2RAD;
            Vector2 p0 = { centers[k].x + cosf(a0) * radius, centers[k].y + sinf(a0) * radius };
            Vector2 p1 = { centers[k].x + cosf(a1) * radius, centers[k].y + sinf(a1) * radius };
            DrawLineEx(p0, p1, 1.0f, color);
            angle += stepLength;
        }
    }
    for (int i = 0; i < 8; i += 2) DrawLineEx(points[i], points[i + 1], 1.0f, color);
}

void DrawRectangleRoundedLinesEx(Rectangle rec, float roundness, int segments, float thick,
                                 Color color)
{
    if (roundness <= 0.0f) {
        DrawRectangleLinesEx(rec, thick, color);
        return;
    }
    float radius = rounded_radius(rec, roundness);
    if (radius <= 0.0f) return;
    if (thick < 0.0f) {
        rec.x += thick;
        rec.y += thick;
        rec.width -= thick * 2.0f;
        rec.height -= thick * 2.0f;
        if (rec.width <= 0.0f || rec.height <= 0.0f) return;
        radius = rounded_radius(rec, roundness);
        segments = rounded_segments(radius, segments);
        rounded_band(rec, radius, radius + thick, -thick, segments, color);
        return;
    }
    float inner = radius - thick;
    if (inner < 0.0f) inner = 0.0f;
    segments = rounded_segments(radius, segments);
    rounded_band(rec, radius, inner, thick, segments, color);
}

void DrawSplineSegmentLinear(Vector2 p1, Vector2 p2, float thick, Color color)
{
    if (thick <= 0.0f) return;
    DrawLineEx(p1, p2, thick, color);
    if (thick > 1.0f) {
        DrawCircleV(p1, thick * 0.5f, color);
        DrawCircleV(p2, thick * 0.5f, color);
    }
}

static void draw_segment_samples(Vector2 prev, Vector2 (*fn)(void *, float), void *ctx,
                                 float thick, Color color)
{
    if (thick <= 0.0f) return;
    Vector2 pts[SPLINE_SEGMENT_DIVISIONS + 1];
    pts[0] = prev;
    for (int i = 1; i <= SPLINE_SEGMENT_DIVISIONS; i++) {
        pts[i] = fn(ctx, (float)i / (float)SPLINE_SEGMENT_DIVISIONS);
    }
    spline_draw_sampled(pts, SPLINE_SEGMENT_DIVISIONS + 1, thick, color);
}

struct BasisCtx { Vector2 p1, p2, p3, p4; };
static Vector2 basis_fn(void *ctx, float t)
{
    struct BasisCtx *c = (struct BasisCtx *)ctx;
    return spline_basis(c->p1, c->p2, c->p3, c->p4, t);
}
static Vector2 catmull_fn(void *ctx, float t)
{
    struct BasisCtx *c = (struct BasisCtx *)ctx;
    return spline_catmull(c->p1, c->p2, c->p3, c->p4, t);
}
struct BezQ { Vector2 p1, c2, p3; };
static Vector2 bezq_fn(void *ctx, float t)
{
    struct BezQ *c = (struct BezQ *)ctx;
    return GetSplinePointBezierQuadratic(c->p1, c->c2, c->p3, t);
}
struct BezC { Vector2 p1, c2, c3, p4; };
static Vector2 bezc_fn(void *ctx, float t)
{
    struct BezC *c = (struct BezC *)ctx;
    return GetSplinePointBezierCubic(c->p1, c->c2, c->c3, c->p4, t);
}

void DrawSplineSegmentBasis(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float thick, Color color)
{
    struct BasisCtx ctx = { p1, p2, p3, p4 };
    draw_segment_samples(spline_basis(p1, p2, p3, p4, 0.0f), basis_fn, &ctx, thick, color);
}

void DrawSplineSegmentCatmullRom(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float thick,
                                 Color color)
{
    struct BasisCtx ctx = { p1, p2, p3, p4 };
    draw_segment_samples(p1, catmull_fn, &ctx, thick, color);
}

void DrawSplineSegmentBezierQuadratic(Vector2 p1, Vector2 c2, Vector2 p3, float thick, Color color)
{
    struct BezQ ctx = { p1, c2, p3 };
    draw_segment_samples(p1, bezq_fn, &ctx, thick, color);
}

void DrawSplineSegmentBezierCubic(Vector2 p1, Vector2 c2, Vector2 c3, Vector2 p4, float thick,
                                  Color color)
{
    struct BezC ctx = { p1, c2, c3, p4 };
    draw_segment_samples(p1, bezc_fn, &ctx, thick, color);
}

void DrawSplineLinear(const Vector2 *points, int pointCount, float thick, Color color)
{
    for (int i = 0; i < (pointCount - 1); i++) {
        DrawSplineSegmentLinear(points[i], points[i + 1], thick, color);
    }
}

void DrawSplineBasis(const Vector2 *points, int pointCount, float thick, Color color)
{
    if (pointCount < 4) return;
    for (int i = 0; i < (pointCount - 3); i++) {
        DrawSplineSegmentBasis(points[i], points[i + 1], points[i + 2], points[i + 3], thick,
                               color);
    }
}

void DrawSplineCatmullRom(const Vector2 *points, int pointCount, float thick, Color color)
{
    if (pointCount < 4) return;
    for (int i = 0; i < (pointCount - 3); i++) {
        DrawSplineSegmentCatmullRom(points[i], points[i + 1], points[i + 2], points[i + 3], thick,
                                    color);
    }
}

void DrawSplineBezierQuadratic(const Vector2 *points, int pointCount, float thick, Color color)
{
    if (pointCount >= 3) {
        for (int i = 0; i < pointCount - 2; i += 2) {
            DrawSplineSegmentBezierQuadratic(points[i], points[i + 1], points[i + 2], thick,
                                             color);
        }
    }
}

void DrawSplineBezierCubic(const Vector2 *points, int pointCount, float thick, Color color)
{
    if (pointCount >= 4) {
        for (int i = 0; i < pointCount - 3; i += 3) {
            DrawSplineSegmentBezierCubic(points[i], points[i + 1], points[i + 2], points[i + 3],
                                         thick, color);
        }
    }
}
