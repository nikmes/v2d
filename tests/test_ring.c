#include <stdint.h>
#include <stdio.h>

#include "v2d_ring.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

int main(void)
{
    uint8_t mem[64];
    V2dRing r;
    v2d_ring_init(&r, mem, sizeof(mem));
    CHECK(v2d_ring_used(&r) == 0u);
    CHECK(v2d_ring_remaining(&r) == 64u);

    void *p0 = v2d_ring_alloc(&r, 12, 4);
    CHECK(p0 == mem);
    CHECK(v2d_ring_used(&r) == 12u);

    void *p1 = v2d_ring_alloc(&r, 4, 8);
    CHECK(p1 == mem + 16);
    CHECK(v2d_ring_used(&r) == 20u);
    CHECK(v2d_ring_remaining(&r) == 44u);

    void *p2 = v2d_ring_alloc(&r, 44, 4);
    CHECK(p2 == mem + 20);
    CHECK(v2d_ring_used(&r) == 64u);
    CHECK(v2d_ring_alloc(&r, 1, 1) == NULL);
    CHECK(v2d_ring_used(&r) == 64u);

    v2d_ring_reset(&r);
    CHECK(v2d_ring_used(&r) == 0u);
    CHECK(v2d_ring_alloc(&r, 65, 1) == NULL);

    CHECK(v2d_ring_alloc(&r, 1, 3) == NULL);
    CHECK(v2d_ring_alloc(&r, 1, 0) == NULL);

    V2dRing empty;
    v2d_ring_init(&empty, NULL, 0);
    CHECK(v2d_ring_alloc(&empty, 1, 1) == NULL);

    if (s_failures) {
        fprintf(stderr, "test_ring: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_ring: ok\n");
    return 0;
}
