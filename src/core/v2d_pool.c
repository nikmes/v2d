#include "v2d_pool.h"

#include <string.h>

static uint32_t align_up(uint32_t value, uint32_t align)
{
    if (align <= 1u) return value;
    return (value + align - 1u) & ~(align - 1u);
}

void v2d_pool_init(V2dPool *p, void *base, uint32_t size)
{
    memset(p, 0, sizeof(*p));
    p->base = (uint8_t *)base;
    p->size = size;
    if (base && size > 0u) {
        p->count = 1u;
        p->blocks[0].offset = 0u;
        p->blocks[0].size = size;
        p->blocks[0].used = 0u;
    }
}

static int insert_block(V2dPool *p, uint32_t at, uint32_t offset, uint32_t size, uint32_t used)
{
    if (p->count >= V2D_POOL_MAX_BLOCKS) return -1;
    for (uint32_t i = p->count; i > at; i--) p->blocks[i] = p->blocks[i - 1u];
    p->blocks[at].offset = offset;
    p->blocks[at].size = size;
    p->blocks[at].used = used;
    p->count++;
    return 0;
}

void *v2d_pool_alloc(V2dPool *p, uint32_t size, uint32_t align)
{
    if (!p || !p->base || size == 0u) return NULL;
    if (align == 0u) align = 1u;

    uint32_t best = UINT32_MAX;
    uint32_t best_off = 0u;
    uint32_t best_waste = UINT32_MAX;
    for (uint32_t i = 0; i < p->count; i++) {
        const V2dPoolBlock *b = &p->blocks[i];
        if (b->used) continue;
        uint32_t off = align_up(b->offset, align);
        if (off < b->offset) continue;
        uint32_t end = b->offset + b->size;
        if (off > end || size > end - off) continue;
        uint32_t waste = b->size - size;
        if (waste < best_waste) {
            best = i;
            best_off = off;
            best_waste = waste;
        }
    }
    if (best == UINT32_MAX) return NULL;

    V2dPoolBlock old = p->blocks[best];
    uint32_t old_end = old.offset + old.size;
    uint32_t alloc_end = best_off + size;

    uint32_t need = 1u;
    if (best_off > old.offset) need++;
    if (alloc_end < old_end) need++;
    if (p->count - 1u + need > V2D_POOL_MAX_BLOCKS) return NULL;

    for (uint32_t i = best; i + 1u < p->count; i++) p->blocks[i] = p->blocks[i + 1u];
    p->count--;

    uint32_t at = best;
    if (best_off > old.offset) {
        if (insert_block(p, at, old.offset, best_off - old.offset, 0u) < 0) return NULL;
        at++;
    }
    if (insert_block(p, at, best_off, size, 1u) < 0) return NULL;
    at++;
    if (alloc_end < old_end) {
        if (insert_block(p, at, alloc_end, old_end - alloc_end, 0u) < 0) return NULL;
    }

    p->used += size;
    if (p->used > p->peak) p->peak = p->used;
    return p->base + best_off;
}

int v2d_pool_free(V2dPool *p, const void *ptr)
{
    if (!p || !p->base || !ptr) return -1;
    if ((const uint8_t *)ptr < p->base || (const uint8_t *)ptr >= p->base + p->size) return -1;
    uint32_t off = (uint32_t)((const uint8_t *)ptr - p->base);

    uint32_t idx = UINT32_MAX;
    for (uint32_t i = 0; i < p->count; i++) {
        if (p->blocks[i].used && p->blocks[i].offset == off) {
            idx = i;
            break;
        }
    }
    if (idx == UINT32_MAX) return -1;

    uint32_t freed = p->blocks[idx].size;
    p->blocks[idx].used = 0u;
    if (p->used >= freed) p->used -= freed;
    else p->used = 0u;

    if (idx + 1u < p->count && !p->blocks[idx + 1u].used &&
        p->blocks[idx].offset + p->blocks[idx].size == p->blocks[idx + 1u].offset) {
        p->blocks[idx].size += p->blocks[idx + 1u].size;
        for (uint32_t i = idx + 1u; i + 1u < p->count; i++) p->blocks[i] = p->blocks[i + 1u];
        p->count--;
    }
    if (idx > 0u && !p->blocks[idx - 1u].used &&
        p->blocks[idx - 1u].offset + p->blocks[idx - 1u].size == p->blocks[idx].offset) {
        p->blocks[idx - 1u].size += p->blocks[idx].size;
        for (uint32_t i = idx; i + 1u < p->count; i++) p->blocks[i] = p->blocks[i + 1u];
        p->count--;
    }
    return 0;
}

uint32_t v2d_pool_used(const V2dPool *p)
{
    return p ? p->used : 0u;
}

uint32_t v2d_pool_peak(const V2dPool *p)
{
    return p ? p->peak : 0u;
}
