#include <stdint.h>
#include <stdio.h>

#include "v2d_defer.h"

static int s_failures;
static int s_order[256];
static int s_order_count;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static void free_cb(void *ptr, uint32_t aux)
{
    if (s_order_count < 256) {
        s_order[s_order_count++] = (int)(uintptr_t)ptr * 100 + (int)aux;
    }
}

int main(void)
{
    V2dDeferQueue q;
    v2d_defer_init(&q);
    CHECK(v2d_defer_pending(&q) == 0u);
    CHECK(q.dropped == 0u);

    CHECK(v2d_defer_push(&q, 5u, (void *)(uintptr_t)1, 10u) == 0);
    CHECK(v2d_defer_push(&q, 5u, (void *)(uintptr_t)2, 20u) == 0);
    CHECK(v2d_defer_push(&q, 7u, (void *)(uintptr_t)3, 30u) == 0);
    CHECK(v2d_defer_pending(&q) == 3u);

    v2d_defer_retire(&q, 4u, free_cb);
    CHECK(s_order_count == 0);
    CHECK(v2d_defer_pending(&q) == 3u);

    v2d_defer_retire(&q, 5u, free_cb);
    CHECK(s_order_count == 2);
    CHECK(s_order[0] == 110);
    CHECK(s_order[1] == 220);
    CHECK(v2d_defer_pending(&q) == 1u);

    CHECK(v2d_defer_push(&q, 8u, (void *)(uintptr_t)4, 40u) == 0);
    v2d_defer_retire(&q, 7u, free_cb);
    CHECK(s_order_count == 3);
    CHECK(s_order[2] == 330);
    CHECK(v2d_defer_pending(&q) == 1u);

    v2d_defer_drain(&q, free_cb);
    CHECK(s_order_count == 4);
    CHECK(s_order[3] == 440);
    CHECK(v2d_defer_pending(&q) == 0u);

    /* Capacity: 64 entries, the 65th is rejected and counted. */
    v2d_defer_init(&q);
    for (uint32_t i = 0; i < V2D_DEFER_CAPACITY; i++) {
        CHECK(v2d_defer_push(&q, 100u, (void *)(uintptr_t)(i + 1u), 0u) == 0);
    }
    CHECK(v2d_defer_pending(&q) == V2D_DEFER_CAPACITY);
    CHECK(v2d_defer_push(&q, 100u, (void *)(uintptr_t)99, 0u) == -1);
    CHECK(q.dropped == 1u);
    CHECK(v2d_defer_pending(&q) == V2D_DEFER_CAPACITY);
    s_order_count = 0;
    v2d_defer_drain(&q, free_cb);
    CHECK(s_order_count == (int)V2D_DEFER_CAPACITY);
    CHECK(v2d_defer_pending(&q) == 0u);

    /* Retirement preserves order of items that remain queued. */
    v2d_defer_init(&q);
    CHECK(v2d_defer_push(&q, 10u, (void *)(uintptr_t)1, 0u) == 0);
    CHECK(v2d_defer_push(&q, 20u, (void *)(uintptr_t)2, 0u) == 0);
    v2d_defer_retire(&q, 10u, free_cb);
    CHECK(v2d_defer_pending(&q) == 1u);
    CHECK(q.items[0].tag == 20u);
    CHECK((uintptr_t)q.items[0].ptr == 2u);

    if (s_failures) {
        fprintf(stderr, "test_defer: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_defer: ok\n");
    return 0;
}
