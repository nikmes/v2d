#include "v2d.h"

#include <string.h>

struct V2dAtlas {
    int width;
    int height;
    int padding;
    int max_entries;
    int count;
    int finalized;
    int cursor_x;
    int cursor_y;
    int row_height;
    V2dAtlasEntry *entries;
};

V2dAtlas *v2d_atlas_create(int width, int height, int padding, int max_entries)
{
    if (width <= 0 || height <= 0 || max_entries <= 0) return NULL;
    if (padding < 0) padding = 0;
    V2dAtlas *atlas = (V2dAtlas *)MemAlloc((unsigned int)sizeof(V2dAtlas));
    if (!atlas) return NULL;
    memset(atlas, 0, sizeof(*atlas));
    atlas->entries = (V2dAtlasEntry *)MemAlloc((unsigned int)((size_t)max_entries * sizeof(V2dAtlasEntry)));
    if (!atlas->entries) {
        MemFree(atlas);
        return NULL;
    }
    atlas->width = width;
    atlas->height = height;
    atlas->padding = padding;
    atlas->max_entries = max_entries;
    return atlas;
}

int v2d_atlas_add(V2dAtlas *atlas, int w, int h, V2dAtlasEntry *out)
{
    if (!atlas || atlas->finalized || w <= 0 || h <= 0) return 0;
    if (atlas->count >= atlas->max_entries) return 0;
    if (w > atlas->width || h > atlas->height) return 0;
    int pad = atlas->padding;
    int cell_w = w + pad;
    int cell_h = h + pad;
    if (atlas->cursor_x + w > atlas->width) {
        atlas->cursor_x = 0;
        atlas->cursor_y += atlas->row_height;
        atlas->row_height = 0;
    }
    if (atlas->cursor_y + h > atlas->height) return 0;
    if (atlas->cursor_x + w > atlas->width) return 0;
    V2dAtlasEntry e;
    e.x = atlas->cursor_x;
    e.y = atlas->cursor_y;
    e.w = w;
    e.h = h;
    atlas->entries[atlas->count] = e;
    atlas->count++;
    if (out) *out = e;
    atlas->cursor_x += cell_w;
    if (cell_h > atlas->row_height) atlas->row_height = cell_h;
    (void)cell_w;
    return 1;
}

int v2d_atlas_finalize(V2dAtlas *atlas)
{
    if (!atlas) return -1;
    atlas->finalized = 1;
    return atlas->count;
}

int v2d_atlas_count(const V2dAtlas *atlas)
{
    return atlas ? atlas->count : 0;
}

const V2dAtlasEntry *v2d_atlas_entries(const V2dAtlas *atlas)
{
    return atlas ? atlas->entries : NULL;
}

void v2d_atlas_free(V2dAtlas *atlas)
{
    if (!atlas) return;
    MemFree(atlas->entries);
    MemFree(atlas);
}
