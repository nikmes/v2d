#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "v2d_pool.h"
#include "v2d_texload.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static uint32_t ref_swizzle_index(int x, int y, int w, int h)
{
    int m = w < h ? w : h;
    int k = 0;
    for (int t = m; t > 1; t >>= 1) k++;
    uint32_t low = 0;
    for (int i = 0; i < k; i++) {
        low |= (uint32_t)((x >> i) & 1) << (2 * i + 1);
        low |= (uint32_t)((y >> i) & 1) << (2 * i);
    }
    return low + (uint32_t)(((x >> k) + (y >> k)) << (2 * k));
}

static void test_layout(void)
{
    CHECK(v2d_tex_is_pot(1) && v2d_tex_is_pot(2) && v2d_tex_is_pot(64));
    CHECK(!v2d_tex_is_pot(0) && !v2d_tex_is_pot(3) && !v2d_tex_is_pot(40));
    CHECK(v2d_tex_max_mips(1, 1) == 1);
    CHECK(v2d_tex_max_mips(4, 4) == 3);
    CHECK(v2d_tex_max_mips(8, 4) == 3);
    CHECK(v2d_tex_max_mips(4, 8) == 3);
    CHECK(v2d_tex_max_mips(40, 24) == 5); /* floor(log2(24)) + 1 */

    /* Swizzled POT: levels packed tightly, element count = pixels. */
    CHECK(v2d_tex_level_size(4, 4, 0, 3, V2D_TEX_RGBA8, 1) == 64);
    CHECK(v2d_tex_level_size(4, 4, 1, 3, V2D_TEX_RGBA8, 1) == 16);
    CHECK(v2d_tex_level_size(4, 4, 2, 3, V2D_TEX_RGBA8, 1) == 4);
    CHECK(v2d_tex_chain_size(4, 4, 3, V2D_TEX_RGBA8, 1) == 84);
    CHECK(v2d_tex_level_offset(4, 4, 2, 3, V2D_TEX_RGBA8, 1) == 80);
    CHECK(v2d_tex_level_size(8, 4, 1, 3, V2D_TEX_RGBA8, 1) == 32);
    CHECK(v2d_tex_level_size(8, 4, 2, 3, V2D_TEX_RGBA8, 1) == 8);
    CHECK(v2d_tex_chain_size(8, 4, 3, V2D_TEX_RGBA8, 1) == 128 + 32 + 8);
    CHECK(v2d_tex_level_offset(8, 4, 2, 3, V2D_TEX_RGBA8, 1) == 160);
    CHECK(v2d_tex_level_size(8, 4, 0, 3, V2D_TEX_A8, 1) == 32);

    /* Linear: rows padded to 8 pixels; with mipmaps, layout dims are POT-rounded. */
    CHECK(v2d_tex_level_size(5, 3, 0, 1, V2D_TEX_RGBA8, 0) == 8 * 3 * 4);
    CHECK(v2d_tex_chain_size(5, 3, 1, V2D_TEX_RGBA8, 0) == 8 * 3 * 4);
    CHECK(v2d_tex_chain_size(5, 3, 2, V2D_TEX_RGBA8, 0) == 8 * 4 * 4 + 8 * 2 * 4);
    CHECK(v2d_tex_chain_size(8, 4, 3, V2D_TEX_RGBA8, 0) == 128 + 64 + 32);
    CHECK(v2d_tex_level_offset(8, 4, 2, 3, V2D_TEX_RGBA8, 0) == 192);
    /* NPOT 40x24 with 5 mips: layout 64x32, levels 64x32,32x16,16x8,8x4,4x2 (row align 8). */
    CHECK(v2d_tex_chain_size(40, 24, 5, V2D_TEX_RGBA8, 0) == 8192 + 2048 + 512 + 128 + 64);
    CHECK(v2d_tex_level_offset(40, 24, 1, 5, V2D_TEX_RGBA8, 0) == 8192);
    CHECK(v2d_tex_level_offset(40, 24, 4, 5, V2D_TEX_RGBA8, 0) == 10880);
    CHECK(v2d_tex_level_size(5, 3, 0, 2, V2D_TEX_A8, 0) == 8 * 4);
}

static void test_swizzle_formula(void)
{
    /* 4x4 tile order matching the GXM 32bpp Morton layout. */
    static const int order[16][2] = {
        { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 },
        { 0, 2 }, { 0, 3 }, { 1, 2 }, { 1, 3 },
        { 2, 0 }, { 2, 1 }, { 3, 0 }, { 3, 1 },
        { 2, 2 }, { 2, 3 }, { 3, 2 }, { 3, 3 },
    };
    for (int i = 0; i < 16; i++) {
        uint32_t idx = v2d_tex_swizzle_index(order[i][0], order[i][1], 4, 4);
        CHECK(idx == (uint32_t)i);
        CHECK(idx == ref_swizzle_index(order[i][0], order[i][1], 4, 4));
    }
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            CHECK(v2d_tex_swizzle_index(x, y, 8, 8) == ref_swizzle_index(x, y, 8, 8));
            CHECK(v2d_tex_swizzle_index(x, y & 3, 8, 4) == ref_swizzle_index(x, y & 3, 8, 4));
            CHECK(v2d_tex_swizzle_index(x & 3, y, 4, 8) == ref_swizzle_index(x & 3, y, 4, 8));
        }
    }
    /* Non-square POT: 8x4 has two 4x4 tiles, second at tile index 2 (pixel offset 32). */
    CHECK(v2d_tex_swizzle_index(4, 0, 8, 4) == 16u);
    CHECK(v2d_tex_swizzle_index(5, 1, 8, 4) == 19u);
    CHECK(v2d_tex_swizzle_index(0, 4, 4, 8) == 16u);
}

static void fill_pattern(uint8_t *rgba, int w, int h)
{
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            p[0] = (uint8_t)(x * 17 + y * 3);
            p[1] = (uint8_t)(y * 29 + x * 5);
            p[2] = (uint8_t)(x * 7 + y * 11);
            p[3] = 255;
        }
    }
}

static void test_build_linear_and_swizzled(void)
{
    uint8_t src[8 * 4 * 4];
    fill_pattern(src, 8, 4);

    uint32_t size = v2d_tex_chain_size(8, 4, 3, V2D_TEX_RGBA8, 0);
    (void)size;
    uint8_t out[4096];
    memset(out, 0xAA, sizeof(out));

    /* Linear: rows are copied in order; mips are box-filtered. */
    CHECK(v2d_tex_build_rgba8(src, 8, 4, 3, 0, out, sizeof(out)) == 0);
    CHECK(memcmp(out, src, sizeof(src)) == 0);
    uint8_t *mip1 = out + v2d_tex_level_offset(8, 4, 1, 3, V2D_TEX_RGBA8, 0);
    /* First mip pixel = average of source pixels (0,0),(1,0),(0,1),(1,1). */
    for (int c = 0; c < 3; c++) {
        unsigned sum = src[0 * 4 + c] + src[1 * 4 + c] + src[8 * 4 + c] + src[9 * 4 + c];
        unsigned expected = (sum + 2u) / 4u;
        CHECK(mip1[c] == (uint8_t)expected);
    }
    CHECK(mip1[3] == 255);
    /* Linear 4x2 mip level: row stride is 8 pixels (32 bytes): second row starts at +32. */
    uint8_t *mip1_row1 = mip1 + 32;
    unsigned t0 = src[16 * 4 + 0] + src[17 * 4 + 0] + src[24 * 4 + 0] + src[25 * 4 + 0];
    unsigned t1 = src[18 * 4 + 0] + src[19 * 4 + 0] + src[26 * 4 + 0] + src[27 * 4 + 0];
    CHECK(mip1_row1[0] == (uint8_t)((t0 + 2u) / 4u));
    CHECK(mip1_row1[4] == (uint8_t)((t1 + 2u) / 4u));
    CHECK(mip1[16] == 0); /* padding after 4 pixels is zeroed */

    /* Swizzled: every source pixel lands at the Morton index. */
    uint8_t swz[4096];
    memset(swz, 0xAA, sizeof(swz));
    CHECK(v2d_tex_build_rgba8(src, 8, 4, 3, 1, swz, sizeof(swz)) == 0);
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 8; x++) {
            uint32_t idx = v2d_tex_swizzle_index(x, y, 8, 4);
            CHECK(memcmp(swz + idx * 4u, src + ((size_t)y * 8u + (size_t)x) * 4u, 4) == 0);
        }
    }
    /* The swizzled level 1 and level 2 blocks are independent swizzled surfaces. */
    uint8_t *swz_mip1 = swz + v2d_tex_level_offset(8, 4, 1, 3, V2D_TEX_RGBA8, 1);
    uint32_t idx = v2d_tex_swizzle_index(0, 0, 4, 2);
    CHECK(memcmp(swz_mip1 + idx * 4u, mip1, 4) == 0);

    /* NPOT swizzle is rejected; NPOT linear works. */
    uint8_t npot[5 * 3 * 4];
    fill_pattern(npot, 5, 3);
    uint8_t npot_out[512];
    CHECK(v2d_tex_build_rgba8(npot, 5, 3, 2, 1, npot_out, sizeof(npot_out)) < 0);
    CHECK(v2d_tex_build_rgba8(npot, 5, 3, 2, 0, npot_out, sizeof(npot_out)) == 0);
    CHECK(v2d_tex_build_rgba8(npot, 5, 3, 2, 0, npot_out,
                              v2d_tex_chain_size(5, 3, 2, V2D_TEX_RGBA8, 0) - 1u) < 0);
    CHECK(v2d_tex_build_rgba8(npot, 5, 3, 9, 0, npot_out, sizeof(npot_out)) < 0);
    (void)size;
}

static void test_premultiply(void)
{
    uint8_t px[4 * 4];
    px[0] = 0; px[1] = 255; px[2] = 0; px[3] = 128;
    px[4] = 255; px[5] = 255; px[6] = 255; px[7] = 0;
    px[8] = 200; px[9] = 100; px[10] = 50; px[11] = 255;
    px[12] = 10; px[13] = 20; px[14] = 30; px[15] = 64;
    uint8_t out[64];
    CHECK(v2d_tex_build_rgba8(px, 2, 2, 1, 0, out, sizeof(out)) == 0);
    CHECK(out[0] == 0 && out[1] == 128 && out[2] == 0 && out[3] == 128);
    CHECK(out[4] == 0 && out[5] == 0 && out[6] == 0 && out[7] == 0);
    /* Second row starts at 8-pixel stride: 32 bytes. */
    CHECK(out[32] == 200 && out[33] == 100 && out[34] == 50 && out[35] == 255);
    /* 10*64/255 = 2.5 -> (640+127)/255 = 3; 20*64 -> 5; 30*64 -> 8 */
    CHECK(out[36] == 3 && out[37] == 5 && out[38] == 8 && out[39] == 64);
    CHECK(out[8] == 0 && out[16] == 0); /* row padding zeroed */
}

static void test_pool(void)
{
    static uint8_t arena[1024];
    V2dPool p;
    v2d_pool_init(&p, arena, sizeof(arena));
    CHECK(p.count == 1 && v2d_pool_used(&p) == 0);

    void *a = v2d_pool_alloc(&p, 100, 16);
    CHECK(a == arena);
    void *b = v2d_pool_alloc(&p, 100, 16);
    CHECK(b == arena + 112); /* 100 rounded up to 16-byte alignment */
    void *c = v2d_pool_alloc(&p, 64, 1);
    CHECK(c == arena + 212);
    CHECK(v2d_pool_used(&p) == 100 + 100 + 64);
    CHECK(v2d_pool_peak(&p) == 264);

    CHECK(v2d_pool_free(&p, b) == 0);
    CHECK(v2d_pool_free(&p, b) < 0); /* double free rejected */
    void *d = v2d_pool_alloc(&p, 64, 16);
    CHECK(d == arena + 112); /* reuses the freed block */
    CHECK(v2d_pool_free(&p, a) == 0);
    CHECK(v2d_pool_free(&p, d) == 0);
    CHECK(v2d_pool_free(&p, c) == 0);
    CHECK(p.count == 1 && v2d_pool_used(&p) == 0);

    void *whole = v2d_pool_alloc(&p, sizeof(arena), 16);
    CHECK(whole == arena);
    CHECK(v2d_pool_alloc(&p, 1, 1) == NULL);
    CHECK(v2d_pool_free(&p, whole) == 0);
    CHECK(v2d_pool_alloc(&p, 0, 1) == NULL);
    CHECK(v2d_pool_free(&p, arena + sizeof(arena)) < 0);

    /* Fragmentation: a hole too small is skipped by best-fit. */
    void *x1 = v2d_pool_alloc(&p, 300, 16);
    void *x2 = v2d_pool_alloc(&p, 300, 16);
    void *x3 = v2d_pool_alloc(&p, 300, 16);
    CHECK(x1 && x2 && x3);
    CHECK(v2d_pool_free(&p, x2) == 0);
    void *x4 = v2d_pool_alloc(&p, 200, 16);
    CHECK(x4 == x2);
    void *x5 = v2d_pool_alloc(&p, 500, 16);
    CHECK(x5 == NULL); /* no contiguous 500-byte block left */
    v2d_pool_free(&p, x1);
    v2d_pool_free(&p, x3);
    v2d_pool_free(&p, x4);
    CHECK(v2d_pool_used(&p) == 0);
}

static void test_build_a8(void)
{
    uint8_t src[1024];
    for (int i = 0; i < 1024; i++) src[i] = (uint8_t)(i & 0xFF);
    uint8_t out[2048];
    memset(out, 0xAA, sizeof(out));
    CHECK(v2d_tex_level_size(32, 32, 0, 1, V2D_TEX_A8, 0) == 32u * 32u);
    CHECK(v2d_tex_chain_size(32, 32, 1, V2D_TEX_A8, 0) == 1024u);
    CHECK(v2d_tex_build_a8(src, 32, 32, out, sizeof(out)) == 0);
    CHECK(memcmp(out, src, 1024) == 0);
    CHECK(out[1024] == 0xAA);

    /* NPOT width rows are padded to an 8-pixel stride; padding bytes stay zero. */
    uint8_t small[40 * 4];
    for (int i = 0; i < (int)sizeof(small); i++) small[i] = (uint8_t)(i + 1);
    uint8_t small_out[64 * 4];
    memset(small_out, 0x55, sizeof(small_out));
    CHECK(v2d_tex_chain_size(10, 4, 1, V2D_TEX_A8, 0) == 16u * 4u);
    CHECK(v2d_tex_build_a8(small, 10, 4, small_out, sizeof(small_out)) == 0);
    for (int y = 0; y < 4; y++) {
        CHECK(memcmp(small_out + y * 16, small + y * 10, 10) == 0);
        for (int x = 10; x < 16; x++) CHECK(small_out[y * 16 + x] == 0);
    }
    CHECK(v2d_tex_build_a8(small, 10, 4, small_out, 10) < 0);
    CHECK(v2d_tex_build_a8(NULL, 10, 4, small_out, sizeof(small_out)) < 0);
    CHECK(v2d_tex_build_a8(small, 0, 4, small_out, sizeof(small_out)) < 0);
}

int main(void)
{
    test_layout();
    test_swizzle_formula();
    test_build_linear_and_swizzled();
    test_premultiply();
    test_pool();
    test_build_a8();
    if (s_failures) {
        fprintf(stderr, "test_texture: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_texture: ok\n");
    return 0;
}
