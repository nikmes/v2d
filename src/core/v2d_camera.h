#ifndef V2D_CAMERA_H
#define V2D_CAMERA_H

#include <stdint.h>

typedef struct V2dCamera {
    float offset_x;
    float offset_y;
    float target_x;
    float target_y;
    float rotation_deg;
    float zoom;
    int active;
} V2dCamera;

void v2d_camera_transform(const V2dCamera *cam, float x, float y, float *sx, float *sy);
void v2d_camera_inverse(const V2dCamera *cam, float sx, float sy, float *x, float *y);

#endif /* V2D_CAMERA_H */
