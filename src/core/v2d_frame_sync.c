#include "v2d_frame_sync.h"

void v2d_frame_sync_init(V2dFrameSync *fs, volatile uint32_t *slots)
{
    fs->slots = slots;
    fs->next_frame = 1u;
    fs->current_frame = 0u;
    fs->completed = 0u;
    if (slots) {
        for (uint32_t i = 0; i < V2D_FRAME_SLOTS; i++) slots[i] = 0u;
    }
}

uint32_t v2d_frame_sync_peek_next(const V2dFrameSync *fs)
{
    return fs->next_frame;
}

uint32_t v2d_frame_sync_wait_target(const V2dFrameSync *fs, uint32_t frame)
{
    (void)fs;
    if (frame > V2D_FRAMES_IN_FLIGHT) return frame - V2D_FRAMES_IN_FLIGHT;
    return 0u;
}

void v2d_frame_sync_begin(V2dFrameSync *fs)
{
    fs->current_frame = fs->next_frame;
    fs->next_frame++;
}

void v2d_frame_sync_end(V2dFrameSync *fs)
{
    fs->current_frame = 0u;
}

uint32_t v2d_frame_sync_current(const V2dFrameSync *fs)
{
    return fs->current_frame;
}

uint32_t v2d_frame_sync_slot(uint32_t frame)
{
    return frame % V2D_FRAME_SLOTS;
}

void v2d_frame_sync_poll(V2dFrameSync *fs)
{
    if (!fs->slots) return;
    for (;;) {
        uint32_t next = fs->completed + 1u;
        if (fs->slots[v2d_frame_sync_slot(next)] != next) break;
        fs->completed = next;
    }
}

uint32_t v2d_frame_sync_completed(const V2dFrameSync *fs)
{
    return fs->completed;
}
