#include "raylib.h"
#include "v2d_camera.h"
#include "v2d_batch.h"
#include "v2d_draw.h"

#include <math.h>

static float camera_zoom(const V2dCamera *cam)
{
    return (cam->zoom <= 0.0f) ? 1.0f : cam->zoom;
}

void v2d_camera_transform(const V2dCamera *cam, float x, float y, float *sx, float *sy)
{
    if (!cam || !cam->active) {
        if (sx) *sx = x;
        if (sy) *sy = y;
        return;
    }
    float zoom = camera_zoom(cam);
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
    float zoom = camera_zoom(cam);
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
