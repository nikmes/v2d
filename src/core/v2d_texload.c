#include "v2d_texload.h"

#include <stdlib.h>
#include <string.h>

static int log2_int(int v)
{
    int r = 0;
    while (v > 1) {
        v >>= 1;
        r++;
    }
    return r;
}

static int next_pot(int v)
{
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

static int align_int(int v, int a)
{
    return (v + a - 1) / a * a;
}

static uint32_t part1by1(uint32_t x)
{
    x &= 0x0000FFFFu;
    x = (x ^ (x << 8)) & 0x00FF00FFu;
    x = (x ^ (x << 4)) & 0x0F0F0F0Fu;
    x = (x ^ (x << 2)) & 0x33333333u;
    x = (x ^ (x << 1)) & 0x55555555u;
    return x;
}

int v2d_tex_is_pot(int v)
{
    return v > 0 && (v & (v - 1)) == 0;
}

int v2d_tex_max_mips(int w, int h)
{
    if (w <= 0 || h <= 0) return 0;
    int m = w < h ? w : h;
    return log2_int(m) + 1;
}

static uint32_t element_bytes(V2dTexFormat fmt)
{
    return fmt == V2D_TEX_RGBA8 ? 4u : 1u;
}

/* Layout dimensions (power of two when linear with mipmaps, as GXM requires) of level 0. */
static void layout_dims(int w, int h, int mips, int swizzled, int *lw, int *lh)
{
    if (!swizzled && mips > 1) {
        *lw = next_pot(w);
        *lh = next_pot(h);
    } else {
        *lw = w;
        *lh = h;
    }
}

static void level_layout_dims(int w, int h, int level, int mips, int swizzled,
                              int *lw, int *lh)
{
    int w0, h0;
    layout_dims(w, h, mips, swizzled, &w0, &h0);
    int x = w0 >> level;
    int y = h0 >> level;
    *lw = x > 0 ? x : 1;
    *lh = y > 0 ? y : 1;
}

uint32_t v2d_tex_level_size(int w, int h, int level, int mips, V2dTexFormat fmt, int swizzled)
{
    if (w <= 0 || h <= 0 || level < 0) return 0;
    int lw, lh;
    level_layout_dims(w, h, level, mips, swizzled, &lw, &lh);
    if (!swizzled) lw = align_int(lw, 8);
    return (uint32_t)lw * (uint32_t)lh * element_bytes(fmt);
}

uint32_t v2d_tex_level_offset(int w, int h, int level, int mips, V2dTexFormat fmt, int swizzled)
{
    uint32_t off = 0;
    for (int i = 0; i < level; i++) off += v2d_tex_level_size(w, h, i, mips, fmt, swizzled);
    return off;
}

uint32_t v2d_tex_chain_size(int w, int h, int mips, V2dTexFormat fmt, int swizzled)
{
    if (w <= 0 || h <= 0 || mips <= 0) return 0;
    return v2d_tex_level_offset(w, h, mips, mips, fmt, swizzled);
}

/* Element index of (x, y) in a swizzled POT grid: Morton order with x in odd bits and y
 * in even bits over the largest square that fits, row-major squares for non-square POT. */
uint32_t v2d_tex_swizzle_index(int x, int y, int w, int h)
{
    int m = w < h ? w : h;
    if (m < 1) m = 1;
    int k = log2_int(m);
    uint32_t low = (part1by1((uint32_t)x & (uint32_t)(m - 1)) << 1) |
                   part1by1((uint32_t)y & (uint32_t)(m - 1));
    uint32_t high = ((uint32_t)(x >> k) + (uint32_t)(y >> k)) << (2 * k);
    return low + high;
}

static void premultiply_rgba(uint8_t *pixels, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        uint8_t *p = pixels + (size_t)i * 4u;
        uint32_t a = p[3];
        p[0] = (uint8_t)((p[0] * a + 127u) / 255u);
        p[1] = (uint8_t)((p[1] * a + 127u) / 255u);
        p[2] = (uint8_t)((p[2] * a + 127u) / 255u);
    }
}

static void box_downscale_rgba(const uint8_t *src, int sw, int sh, uint8_t *dst, int dw, int dh)
{
    for (int y = 0; y < dh; y++) {
        int y0 = (int)((int64_t)y * sh / dh);
        int y1 = (int)((int64_t)(y + 1) * sh / dh);
        if (y1 <= y0) y1 = y0 + 1;
        if (y1 > sh) y1 = sh;
        for (int x = 0; x < dw; x++) {
            int x0 = (int)((int64_t)x * sw / dw);
            int x1 = (int)((int64_t)(x + 1) * sw / dw);
            if (x1 <= x0) x1 = x0 + 1;
            if (x1 > sw) x1 = sw;
            uint32_t sum[4] = { 0, 0, 0, 0 };
            uint32_t n = 0;
            for (int sy = y0; sy < y1; sy++) {
                const uint8_t *row = src + ((size_t)sy * (size_t)sw + (size_t)x0) * 4u;
                for (int sx = x0; sx < x1; sx++) {
                    sum[0] += row[0];
                    sum[1] += row[1];
                    sum[2] += row[2];
                    sum[3] += row[3];
                    row += 4;
                    n++;
                }
            }
            uint8_t *out = dst + ((size_t)y * (size_t)dw + (size_t)x) * 4u;
            for (int c = 0; c < 4; c++) {
                out[c] = (uint8_t)((sum[c] + n / 2u) / n);
            }
        }
    }
}

static void layout_level(uint8_t *dst, const uint8_t *src, int lw, int lh, int swizzled)
{
    if (!swizzled) {
        /* Linear rows are padded to an 8-pixel stride. */
        int stride_px = align_int(lw, 8);
        for (int y = 0; y < lh; y++) {
            memcpy(dst + (size_t)y * (size_t)stride_px * 4u,
                   src + (size_t)y * (size_t)lw * 4u, (size_t)lw * 4u);
        }
        return;
    }
    for (int y = 0; y < lh; y++) {
        for (int x = 0; x < lw; x++) {
            uint32_t idx = v2d_tex_swizzle_index(x, y, lw, lh);
            memcpy(dst + (size_t)idx * 4u, src + ((size_t)y * (size_t)lw + (size_t)x) * 4u, 4u);
        }
    }
}

int v2d_tex_build_rgba8(const uint8_t *rgba, int w, int h, int mips, int swizzled,
                        uint8_t *dst, uint32_t dst_size)
{
    if (!rgba || !dst || w <= 0 || h <= 0 || mips <= 0) return -1;
    if (mips > v2d_tex_max_mips(w, h)) return -1;
    if (swizzled && (!v2d_tex_is_pot(w) || !v2d_tex_is_pot(h))) return -1;

    uint32_t need = v2d_tex_chain_size(w, h, mips, V2D_TEX_RGBA8, swizzled);
    if (need == 0 || need > dst_size) return -1;
    memset(dst, 0, need);

    uint8_t *cur = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    if (!cur) return -1;
    memcpy(cur, rgba, (size_t)w * (size_t)h * 4u);
    premultiply_rgba(cur, (uint32_t)w * (uint32_t)h);

    int cw = w;
    int ch = h;
    uint8_t *next = NULL;
    for (int level = 0; level < mips; level++) {
        uint8_t *out = dst + v2d_tex_level_offset(w, h, level, mips, V2D_TEX_RGBA8, swizzled);
        layout_level(out, cur, cw, ch, swizzled);
        if (level + 1 < mips) {
            int nw = cw >> 1;
            int nh = ch >> 1;
            if (nw < 1) nw = 1;
            if (nh < 1) nh = 1;
            free(next);
            next = (uint8_t *)malloc((size_t)nw * (size_t)nh * 4u);
            if (!next) {
                free(cur);
                return -1;
            }
            box_downscale_rgba(cur, cw, ch, next, nw, nh);
            free(cur);
            cur = next;
            next = NULL;
            cw = nw;
            ch = nh;
        }
    }
    free(cur);
    free(next);
    return 0;
}

int v2d_tex_build_a8(const uint8_t *a8, int w, int h, uint8_t *dst, uint32_t dst_size)
{
    if (!a8 || !dst || w <= 0 || h <= 0) return -1;
    uint32_t need = v2d_tex_chain_size(w, h, 1, V2D_TEX_A8, 0);
    if (need == 0u || need > dst_size) return -1;
    int stride = align_int(w, 8);
    memset(dst, 0, need);
    for (int y = 0; y < h; y++) {
        memcpy(dst + (size_t)y * (size_t)stride, a8 + (size_t)y * (size_t)w, (size_t)w);
    }
    return 0;
}
