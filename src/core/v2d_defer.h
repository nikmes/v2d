#ifndef V2D_DEFER_H
#define V2D_DEFER_H

#include <stdint.h>

#define V2D_DEFER_CAPACITY 64u

typedef struct V2dDeferItem {
    uint32_t tag;
    void *ptr;
    uint32_t aux;
} V2dDeferItem;

typedef void (*V2dDeferFreeFn)(void *ptr, uint32_t aux);

typedef struct V2dDeferQueue {
    V2dDeferItem items[V2D_DEFER_CAPACITY];
    uint32_t count;
    uint32_t dropped;
} V2dDeferQueue;

void v2d_defer_init(V2dDeferQueue *q);
int v2d_defer_push(V2dDeferQueue *q, uint32_t tag, void *ptr, uint32_t aux);
void v2d_defer_retire(V2dDeferQueue *q, uint32_t completed, V2dDeferFreeFn fn);
void v2d_defer_drain(V2dDeferQueue *q, V2dDeferFreeFn fn);
uint32_t v2d_defer_pending(const V2dDeferQueue *q);

#endif /* V2D_DEFER_H */
