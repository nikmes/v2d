#include "v2d_ring.h"

#include <stddef.h>

void v2d_ring_init(V2dRing *r, void *base, uint32_t capacity)
{
    r->base = (uint8_t *)base;
    r->capacity = capacity;
    r->used = 0;
}

void v2d_ring_reset(V2dRing *r)
{
    r->used = 0;
}

void *v2d_ring_alloc(V2dRing *r, uint32_t size, uint32_t align)
{
    if (!r->base || align == 0 || (align & (align - 1u)) != 0) return NULL;
    uint32_t aligned = (r->used + align - 1u) & ~(align - 1u);
    if (aligned > r->capacity || size > r->capacity - aligned) return NULL;
    void *p = r->base + aligned;
    r->used = aligned + size;
    return p;
}

uint32_t v2d_ring_used(const V2dRing *r)
{
    return r->used;
}

uint32_t v2d_ring_remaining(const V2dRing *r)
{
    return r->capacity - r->used;
}
