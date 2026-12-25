#ifndef V2D_LIFECYCLE_H
#define V2D_LIFECYCLE_H

void v2d_lifecycle_reset(void);
void v2d_lifecycle_request_close(void);
int v2d_lifecycle_close_requested(void);

#endif /* V2D_LIFECYCLE_H */
