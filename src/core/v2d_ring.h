#ifndef V2D_RING_H
#define V2D_RING_H

#include <stdint.h>

typedef struct V2dRing {
    uint8_t *base;
    uint32_t capacity;
    uint32_t used;
} V2dRing;

void v2d_ring_init(V2dRing *r, void *base, uint32_t capacity);
void v2d_ring_reset(V2dRing *r);
void *v2d_ring_alloc(V2dRing *r, uint32_t size, uint32_t align);
uint32_t v2d_ring_used(const V2dRing *r);
uint32_t v2d_ring_remaining(const V2dRing *r);

#endif /* V2D_RING_H */
