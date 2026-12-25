#include "raylib.h"
#include "v2d_camera.h"
#include "v2d_batch.h"
#include "v2d_draw.h"

#include <math.h>

void v2d_camera_transform(const V2dCamera *cam, float x, float y, float *sx, float *sy)
{
    if (!cam || !cam->active) {
        if (sx) *sx = x;
        if (sy) *sy = y;
        return;
    }
    float zoom = cam->zoom;
    float dx = (x - cam->target_x) * zoom;
    float dy = (y - cam->target_y) * zoom;
    float angle = cam->rotation_deg * DEG2RAD;
    float c = cosf(angle);
    float s = sinf(angle);
    float rx = dx * c - dy * s;
    float ry = dx * s + dy * c;
    if (sx) *sx = rx + cam->offset_x;
    if (sy) *sy = ry + cam->offset_y;
}

void v2d_camera_inverse(const V2dCamera *cam, float sx, float sy, float *x, float *y)
{
    if (!cam || !cam->active) {
        if (x) *x = sx;
        if (y) *y = sy;
        return;
    }
    float zoom = cam->zoom;
    float dx = sx - cam->offset_x;
    float dy = sy - cam->offset_y;
    float angle = cam->rotation_deg * DEG2RAD;
    float c = cosf(angle);
    float s = sinf(angle);
    float rx = (dx * c + dy * s) / zoom;
    float ry = (-dx * s + dy * c) / zoom;
    if (x) *x = rx + cam->target_x;
    if (y) *y = ry + cam->target_y;
}

static V2dCamera camera_from_public(Camera2D camera)
{
    V2dCamera cam;
    cam.offset_x = camera.offset.x;
    cam.offset_y = camera.offset.y;
    cam.target_x = camera.target.x;
    cam.target_y = camera.target.y;
    cam.rotation_deg = camera.rotation;
    cam.zoom = camera.zoom;
    cam.active = 1;
    return cam;
}

void BeginMode2D(Camera2D camera)
{
    V2dBatch *b = v2d__draw_batch();
    if (!b) return;
    v2d_batch_set_camera(b, camera.offset.x, camera.offset.y, camera.target.x, camera.target.y,
                         camera.rotation, camera.zoom);
}

void EndMode2D(void)
{
    V2dBatch *b = v2d__draw_batch();
    if (b) v2d_batch_clear_camera(b);
}

Vector2 GetWorldToScreen2D(Vector2 position, Camera2D camera)
{
    V2dCamera cam = camera_from_public(camera);
    Vector2 result;
    v2d_camera_transform(&cam, position.x, position.y, &result.x, &result.y);
    return result;
}

Vector2 GetScreenToWorld2D(Vector2 position, Camera2D camera)
{
    V2dCamera cam = camera_from_public(camera);
    Vector2 result;
    v2d_camera_inverse(&cam, position.x, position.y, &result.x, &result.y);
    return result;
}

static Matrix mat_mul(Matrix a, Matrix b)
{
    Matrix r;
    r.m0 = a.m0 * b.m0 + a.m1 * b.m4 + a.m2 * b.m8 + a.m3 * b.m12;
    r.m1 = a.m0 * b.m1 + a.m1 * b.m5 + a.m2 * b.m9 + a.m3 * b.m13;
    r.m2 = a.m0 * b.m2 + a.m1 * b.m6 + a.m2 * b.m10 + a.m3 * b.m14;
    r.m3 = a.m0 * b.m3 + a.m1 * b.m7 + a.m2 * b.m11 + a.m3 * b.m15;
    r.m4 = a.m4 * b.m0 + a.m5 * b.m4 + a.m6 * b.m8 + a.m7 * b.m12;
    r.m5 = a.m4 * b.m1 + a.m5 * b.m5 + a.m6 * b.m9 + a.m7 * b.m13;
    r.m6 = a.m4 * b.m2 + a.m5 * b.m6 + a.m6 * b.m10 + a.m7 * b.m14;
    r.m7 = a.m4 * b.m3 + a.m5 * b.m7 + a.m6 * b.m11 + a.m7 * b.m15;
    r.m8 = a.m8 * b.m0 + a.m9 * b.m4 + a.m10 * b.m8 + a.m11 * b.m12;
    r.m9 = a.m8 * b.m1 + a.m9 * b.m5 + a.m10 * b.m9 + a.m11 * b.m13;
    r.m10 = a.m8 * b.m2 + a.m9 * b.m6 + a.m10 * b.m10 + a.m11 * b.m14;
    r.m11 = a.m8 * b.m3 + a.m9 * b.m7 + a.m10 * b.m11 + a.m11 * b.m15;
    r.m12 = a.m12 * b.m0 + a.m13 * b.m4 + a.m14 * b.m8 + a.m15 * b.m12;
    r.m13 = a.m12 * b.m1 + a.m13 * b.m5 + a.m14 * b.m9 + a.m15 * b.m13;
    r.m14 = a.m12 * b.m2 + a.m13 * b.m6 + a.m14 * b.m10 + a.m15 * b.m14;
    r.m15 = a.m12 * b.m3 + a.m13 * b.m7 + a.m14 * b.m11 + a.m15 * b.m15;
    return r;
}

static Matrix mat_translate(float x, float y, float z)
{
    Matrix r = { 0 };
    r.m0 = 1.0f;
    r.m5 = 1.0f;
    r.m10 = 1.0f;
    r.m15 = 1.0f;
    r.m12 = x;
    r.m13 = y;
    r.m14 = z;
    return r;
}

static Matrix mat_scale(float x, float y, float z)
{
    Matrix r = { 0 };
    r.m0 = x;
    r.m5 = y;
    r.m10 = z;
    r.m15 = 1.0f;
    return r;
}

static Matrix mat_rotate_z(float angle)
{
    Matrix r = { 0 };
    float c = cosf(angle);
    float s = sinf(angle);
    r.m0 = c;
    r.m1 = s;
    r.m4 = -s;
    r.m5 = c;
    r.m10 = 1.0f;
    r.m15 = 1.0f;
    return r;
}

Matrix GetCameraMatrix2D(Camera2D camera)
{
    Matrix origin = mat_translate(-camera.target.x, -camera.target.y, 0.0f);
    Matrix rotation = mat_rotate_z(camera.rotation * DEG2RAD);
    Matrix scale = mat_scale(camera.zoom, camera.zoom, 1.0f);
    Matrix translation = mat_translate(camera.offset.x, camera.offset.y, 0.0f);
    return mat_mul(mat_mul(origin, mat_mul(scale, rotation)), translation);
}
