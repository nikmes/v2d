#ifndef V2D_GESTURES_H
#define V2D_GESTURES_H

void v2d__gestures_init(void);
void v2d__gestures_update(int pointCount, const float *x, const float *y, double currentTime);

#endif /* V2D_GESTURES_H */
