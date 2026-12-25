#ifndef V2D_POOL_H
#define V2D_POOL_H

#include <stdint.h>

#define V2D_POOL_MAX_BLOCKS 256u

typedef struct V2dPoolBlock {
    uint32_t offset;
    uint32_t size;
    uint32_t used;
} V2dPoolBlock;

typedef struct V2dPool {
    uint8_t *base;
    uint32_t size;
    uint32_t used;
    uint32_t peak;
    uint32_t count;
    V2dPoolBlock blocks[V2D_POOL_MAX_BLOCKS];
} V2dPool;

void v2d_pool_init(V2dPool *p, void *base, uint32_t size);
void *v2d_pool_alloc(V2dPool *p, uint32_t size, uint32_t align);
int v2d_pool_free(V2dPool *p, const void *ptr);
uint32_t v2d_pool_used(const V2dPool *p);
uint32_t v2d_pool_peak(const V2dPool *p);

#endif /* V2D_POOL_H */
