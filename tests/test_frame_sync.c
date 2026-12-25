#include <stdint.h>
#include <stdio.h>

#include "v2d_frame_sync.h"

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
    uint32_t slots[V2D_FRAME_SLOTS];
    V2dFrameSync fs;

    for (uint32_t i = 0; i < V2D_FRAME_SLOTS; i++) slots[i] = 0xDEADu;
    v2d_frame_sync_init(&fs, slots);
    for (uint32_t i = 0; i < V2D_FRAME_SLOTS; i++) CHECK(slots[i] == 0u);

    CHECK(v2d_frame_sync_peek_next(&fs) == 1u);
    CHECK(v2d_frame_sync_current(&fs) == 0u);
    CHECK(v2d_frame_sync_completed(&fs) == 0u);
    CHECK(v2d_frame_sync_wait_target(&fs, 1u) == 0u);
    CHECK(v2d_frame_sync_wait_target(&fs, 2u) == 0u);
    CHECK(v2d_frame_sync_wait_target(&fs, 3u) == 0u);
    CHECK(v2d_frame_sync_wait_target(&fs, 4u) == 1u);
    CHECK(v2d_frame_sync_wait_target(&fs, 5u) == 2u);
    CHECK(v2d_frame_sync_wait_target(&fs, 10u) == 7u);
    CHECK(v2d_frame_sync_slot(0u) == 0u);
    CHECK(v2d_frame_sync_slot(7u) == 7u);
    CHECK(v2d_frame_sync_slot(8u) == 0u);
    CHECK(v2d_frame_sync_slot(9u) == 1u);

    for (uint32_t f = 1u; f <= 10u; f++) {
        if (f > 3u) CHECK(v2d_frame_sync_wait_target(&fs, f) == f - 3u);
        v2d_frame_sync_begin(&fs);
        CHECK(v2d_frame_sync_current(&fs) == f);
        CHECK(v2d_frame_sync_peek_next(&fs) == f + 1u);

        uint32_t c0 = v2d_frame_sync_completed(&fs);
        v2d_frame_sync_poll(&fs);
        CHECK(v2d_frame_sync_completed(&fs) == c0);

        slots[v2d_frame_sync_slot(f)] = f;
        v2d_frame_sync_poll(&fs);
        CHECK(v2d_frame_sync_completed(&fs) == f);
        v2d_frame_sync_end(&fs);
        CHECK(v2d_frame_sync_current(&fs) == 0u);
    }

    /* Out-of-order slot writes: completed advances only in order. */
    v2d_frame_sync_init(&fs, slots);
    slots[v2d_frame_sync_slot(2u)] = 2u;
    v2d_frame_sync_poll(&fs);
    CHECK(v2d_frame_sync_completed(&fs) == 0u);
    slots[v2d_frame_sync_slot(1u)] = 1u;
    v2d_frame_sync_poll(&fs);
    CHECK(v2d_frame_sync_completed(&fs) == 2u);

    /* A later frame's slot does not advance completed early. */
    slots[v2d_frame_sync_slot(5u)] = 5u;
    v2d_frame_sync_poll(&fs);
    CHECK(v2d_frame_sync_completed(&fs) == 2u);

    /* Slots wrap and overwrite frame 1/2 values with 9/10. */
    for (uint32_t f = 3u; f <= 10u; f++) slots[v2d_frame_sync_slot(f)] = f;
    v2d_frame_sync_poll(&fs);
    CHECK(v2d_frame_sync_completed(&fs) == 10u);

    if (s_failures) {
        fprintf(stderr, "test_frame_sync: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_frame_sync: ok\n");
    return 0;
}
