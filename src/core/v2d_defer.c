#include "v2d_defer.h"

void v2d_defer_init(V2dDeferQueue *q)
{
    q->count = 0u;
    q->dropped = 0u;
}

int v2d_defer_push(V2dDeferQueue *q, uint32_t tag, void *ptr, uint32_t aux)
{
    if (q->count >= V2D_DEFER_CAPACITY) {
        q->dropped++;
        return -1;
    }
    V2dDeferItem *it = &q->items[q->count++];
    it->tag = tag;
    it->ptr = ptr;
    it->aux = aux;
    return 0;
}

void v2d_defer_retire(V2dDeferQueue *q, uint32_t completed, V2dDeferFreeFn fn)
{
    uint32_t write = 0u;
    for (uint32_t i = 0; i < q->count; i++) {
        V2dDeferItem it = q->items[i];
        if (it.tag <= completed) {
            if (fn) fn(it.ptr, it.aux);
        } else {
            q->items[write++] = it;
        }
    }
    q->count = write;
}

void v2d_defer_drain(V2dDeferQueue *q, V2dDeferFreeFn fn)
{
    uint32_t n = q->count;
    for (uint32_t i = 0; i < n; i++) {
        if (fn) fn(q->items[i].ptr, q->items[i].aux);
    }
    q->count = 0u;
}

uint32_t v2d_defer_pending(const V2dDeferQueue *q)
{
    return q->count;
}
