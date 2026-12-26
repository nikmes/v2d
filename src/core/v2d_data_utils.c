#include "raylib.h"
#include <stdarg.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static void log_msg(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

#define SDEFL_IMPLEMENTATION
#include "sdefl.h"
#define SINFL_IMPLEMENTATION
#include "sinfl.h"

#define V2D_MAX_DECOMPRESSION_SIZE (64 * 1024 * 1024)

/* ---- DEFLATE (raw, RFC 1951) ---- */

unsigned char *CompressData(const unsigned char *data, int dataSize, int *compDataSize)
{
    if (compDataSize) *compDataSize = 0;
    if (!compDataSize || !data || dataSize <= 0) {
        log_msg(LOG_WARNING, "SYSTEM: CompressData: invalid input");
        return NULL;
    }
    int bounds = sdefl_bound(dataSize);
    if (bounds <= 0) return NULL;
    struct sdefl *s = (struct sdefl *)MemAlloc((unsigned int)sizeof(struct sdefl));
    if (!s) return NULL;
    unsigned char *out = (unsigned char *)MemAlloc((unsigned int)bounds);
    if (!out) {
        MemFree(s);
        return NULL;
    }
    int size = sdeflate(s, out, data, dataSize, 8);
    MemFree(s);
    if (size <= 0 || size > bounds) {
        MemFree(out);
        log_msg(LOG_WARNING, "SYSTEM: CompressData: compression failed");
        return NULL;
    }
    *compDataSize = size;
    log_msg(LOG_INFO, "SYSTEM: Compress data: Original size: %i -> Comp. size: %i", dataSize,
             size);
    return out;
}

unsigned char *DecompressData(const unsigned char *compData, int compDataSize, int *dataSize)
{
    if (dataSize) *dataSize = 0;
    if (!dataSize || !compData || compDataSize <= 0) {
        log_msg(LOG_WARNING, "SYSTEM: DecompressData: invalid input");
        return NULL;
    }
    long long initial = (long long)compDataSize * 4LL;
    if (initial < 65536LL) initial = 65536LL;
    if (initial > V2D_MAX_DECOMPRESSION_SIZE) initial = V2D_MAX_DECOMPRESSION_SIZE;
    int cap = (int)initial;
    for (;;) {
        unsigned char *buf = (unsigned char *)MemAlloc((unsigned int)cap);
        if (!buf) return NULL;
        int size = sinflate(buf, cap, compData, compDataSize);
        if (size >= 0) {
            unsigned char *out = (unsigned char *)MemAlloc(size > 0 ? (unsigned int)size : 1u);
            if (!out) {
                MemFree(buf);
                return NULL;
            }
            if (size > 0) memcpy(out, buf, (size_t)size);
            memset(buf, 0, (size_t)cap);
            MemFree(buf);
            *dataSize = size;
            log_msg(LOG_INFO, "SYSTEM: Decompress data: Comp. size: %i -> Original size: %i",
                     compDataSize, size);
            return out;
        }
        MemFree(buf);
        if (cap >= V2D_MAX_DECOMPRESSION_SIZE) break;
        cap = (cap > V2D_MAX_DECOMPRESSION_SIZE / 2) ? V2D_MAX_DECOMPRESSION_SIZE : cap * 2;
    }
    log_msg(LOG_WARNING, "SYSTEM: DecompressData: invalid or oversized DEFLATE stream");
    return NULL;
}

/* ---- Base64 (RFC 4648) ---- */

char *EncodeDataBase64(const unsigned char *data, int dataSize, int *outputSize)
{
    static const char table[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (outputSize) *outputSize = 0;
    if (!outputSize || dataSize < 0 || (!data && dataSize > 0)) return NULL;
    long long padded = dataSize;
    while (padded % 3 != 0) padded++;
    long long estimated = 4LL * (padded / 3) + 1;
    if (estimated > 0x7FFFFFFFLL) return NULL;
    char *out = (char *)MemAlloc((unsigned int)estimated);
    if (!out) return NULL;
    int padding = (int)(padded - dataSize);
    int count = 0;
    for (int i = 0; i < dataSize; i += 3) {
        unsigned int a = data[i];
        unsigned int b = (i + 1 < dataSize) ? data[i + 1] : 0u;
        unsigned int c = (i + 2 < dataSize) ? data[i + 2] : 0u;
        unsigned int pack = (a << 16) | (b << 8) | c;
        out[count++] = table[(pack >> 18) & 0x3f];
        out[count++] = table[(pack >> 12) & 0x3f];
        out[count++] = table[(pack >> 6) & 0x3f];
        out[count++] = table[pack & 0x3f];
    }
    for (int p = 0; p < padding; p++) out[count - p - 1] = '=';
    out[count++] = '\0';
    *outputSize = count;
    return out;
}

unsigned char *DecodeDataBase64(const char *text, int *outputSize)
{
    static const unsigned char table[256] = {
        ['A'] = 0,  ['B'] = 1,  ['C'] = 2,  ['D'] = 3,  ['E'] = 4,  ['F'] = 5,  ['G'] = 6,
        ['H'] = 7,  ['I'] = 8,  ['J'] = 9,  ['K'] = 10, ['L'] = 11, ['M'] = 12, ['N'] = 13,
        ['O'] = 14, ['P'] = 15, ['Q'] = 16, ['R'] = 17, ['S'] = 18, ['T'] = 19, ['U'] = 20,
        ['V'] = 21, ['W'] = 22, ['X'] = 23, ['Y'] = 24, ['Z'] = 25, ['a'] = 26, ['b'] = 27,
        ['c'] = 28, ['d'] = 29, ['e'] = 30, ['f'] = 31, ['g'] = 32, ['h'] = 33, ['i'] = 34,
        ['j'] = 35, ['k'] = 36, ['l'] = 37, ['m'] = 38, ['n'] = 39, ['o'] = 40, ['p'] = 41,
        ['q'] = 42, ['r'] = 43, ['s'] = 44, ['t'] = 45, ['u'] = 46, ['v'] = 47, ['w'] = 48,
        ['x'] = 49, ['y'] = 50, ['z'] = 51, ['0'] = 52, ['1'] = 53, ['2'] = 54, ['3'] = 55,
        ['4'] = 56, ['5'] = 57, ['6'] = 58, ['7'] = 59, ['8'] = 60, ['9'] = 61, ['+'] = 62,
        ['/'] = 63
    };
    if (outputSize) *outputSize = 0;
    if (!outputSize || !text) return NULL;
    int len = (int)strlen(text);
    int ending = len - 1;
    int padding = 0;
    while (ending >= 0 && text[ending] == '=') {
        padding++;
        ending--;
    }
    int estimated = 3 * (len / 4) - padding;
    if (estimated < 0) estimated = 0;
    int maxSize = 3 * (len / 4);
    unsigned char *out = (unsigned char *)MemAlloc((unsigned int)(maxSize > 0 ? maxSize : 1));
    if (!out) return NULL;
    int count = 0;
    for (int i = 0; i < len;) {
        if (i + 2 >= len) {
            log_msg(LOG_WARNING, "BASE64: Decoding error: Input data size is not valid");
            break;
        }
        if (count + 3 > maxSize) {
            log_msg(LOG_WARNING, "BASE64: Decoding error: Output data size is too small");
            break;
        }
        unsigned int a = table[(unsigned char)text[i]];
        unsigned int b = table[(unsigned char)text[i + 1]];
        unsigned int c = (i + 2 < len && text[i + 2] != '=') ? table[(unsigned char)text[i + 2]] : 0u;
        unsigned int d = (i + 3 < len && text[i + 3] != '=') ? table[(unsigned char)text[i + 3]] : 0u;
        unsigned int pack = (a << 18) | (b << 12) | (c << 6) | d;
        out[count + 0] = (unsigned char)((pack >> 16) & 0xff);
        out[count + 1] = (unsigned char)((pack >> 8) & 0xff);
        out[count + 2] = (unsigned char)(pack & 0xff);
        count += 3;
        i += 4;
    }
    if (estimated != count - padding) {
        log_msg(LOG_WARNING, "BASE64: Decoded size differs from estimation");
    }
    *outputSize = estimated;
    return out;
}

/* ---- CRC32 ---- */

unsigned int ComputeCRC32(const unsigned char *data, int dataSize)
{
    if (!data || dataSize <= 0) {
        if (dataSize < 0 || (!data && dataSize > 0)) {
            log_msg(LOG_WARNING, "SYSTEM: ComputeCRC32: invalid input");
        }
        return 0;
    }
    unsigned int crc = 0xFFFFFFFFu;
    for (int i = 0; i < dataSize; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

/* ---- MD5 ---- */

static uint32_t rotl32(uint32_t v, unsigned int n)
{
    return (v << n) | (v >> (32u - n));
}

static uint32_t rotr32(uint32_t v, unsigned int n)
{
    return (v >> n) | (v << (32u - n));
}

static uint32_t load_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint32_t load_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) |
           (uint32_t)p[3];
}

static void md5_block(uint32_t h[4], const unsigned char *block)
{
    static const uint32_t k[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613,
        0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193,
        0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d,
        0x02441453, 0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed,
        0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122,
        0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa,
        0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665, 0xf4292244,
        0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb,
        0xeb86d391
    };
    static const unsigned int r[64] = {
        7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5,  9,  14, 20, 5,  9,
        14, 20, 5,  9,  14, 20, 5,  9,  14, 20, 4,  11, 16, 23, 4,  11, 16, 23, 4,  11, 16,
        23, 4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
    };
    uint32_t w[16];
    for (int i = 0; i < 16; i++) w[i] = load_le32(block + i * 4);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f, g;
        if (i < 16) {
            f = (b & c) | (~b & d);
            g = (uint32_t)i;
        } else if (i < 32) {
            f = (d & b) | (~d & c);
            g = (uint32_t)((5 * i + 1) % 16);
        } else if (i < 48) {
            f = b ^ c ^ d;
            g = (uint32_t)((3 * i + 5) % 16);
        } else {
            f = c ^ (b | ~d);
            g = (uint32_t)((7 * i) % 16);
        }
        uint32_t temp = d;
        d = c;
        c = b;
        b = b + rotl32(a + f + k[i] + w[g], r[i]);
        a = temp;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
}

unsigned int *ComputeMD5(const unsigned char *data, int dataSize)
{
    static uint32_t h[4];
    if (!data && dataSize > 0) {
        log_msg(LOG_WARNING, "SYSTEM: ComputeMD5: invalid input");
        memset(h, 0, sizeof(h));
        return h;
    }
    if (dataSize < 0) dataSize = 0;
    h[0] = 0x67452301u;
    h[1] = 0xefcdab89u;
    h[2] = 0x98badcfeu;
    h[3] = 0x10325476u;
    int full = dataSize / 64;
    for (int i = 0; i < full; i++) md5_block(h, data + i * 64);
    unsigned char tail[128];
    memset(tail, 0, sizeof(tail));
    int rem = dataSize % 64;
    if (rem > 0) memcpy(tail, data + full * 64, (size_t)rem);
    tail[rem] = 0x80;
    int tailLen = (rem < 56) ? 64 : 128;
    uint64_t bits = (uint64_t)dataSize * 8ull;
    for (int i = 0; i < 8; i++) tail[tailLen - 8 + i] = (unsigned char)(bits >> (8 * i));
    md5_block(h, tail);
    if (tailLen == 128) md5_block(h, tail + 64);
    return h;
}

/* ---- SHA-1 ---- */

static void sha1_block(uint32_t h[5], const unsigned char *block)
{
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = load_be32(block + i * 4);
    for (int i = 16; i < 80; i++) w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999u;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }
        uint32_t temp = rotl32(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = rotl32(b, 30);
        b = a;
        a = temp;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
}

unsigned int *ComputeSHA1(const unsigned char *data, int dataSize)
{
    static uint32_t h[5];
    if (!data && dataSize > 0) {
        log_msg(LOG_WARNING, "SYSTEM: ComputeSHA1: invalid input");
        memset(h, 0, sizeof(h));
        return h;
    }
    if (dataSize < 0) dataSize = 0;
    h[0] = 0x67452301u;
    h[1] = 0xEFCDAB89u;
    h[2] = 0x98BADCFEu;
    h[3] = 0x10325476u;
    h[4] = 0xC3D2E1F0u;
    int full = dataSize / 64;
    for (int i = 0; i < full; i++) sha1_block(h, data + i * 64);
    unsigned char tail[128];
    memset(tail, 0, sizeof(tail));
    int rem = dataSize % 64;
    if (rem > 0) memcpy(tail, data + full * 64, (size_t)rem);
    tail[rem] = 0x80;
    int tailLen = (rem < 56) ? 64 : 128;
    uint64_t bits = (uint64_t)dataSize * 8ull;
    for (int i = 0; i < 8; i++) {
        tail[tailLen - 8 + i] = (unsigned char)(bits >> (56 - 8 * i));
    }
    sha1_block(h, tail);
    if (tailLen == 128) sha1_block(h, tail + 64);
    return h;
}

/* ---- SHA-256 ---- */

static void sha256_block(uint32_t h[8], const unsigned char *block)
{
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4,
        0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe,
        0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f,
        0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
        0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc,
        0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
        0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116,
        0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
        0xc67178f2
    };
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = load_be32(block + i * 4);
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = hh + s1 + ch + k[i] + w[i];
        uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + maj;
        hh = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    h[5] += f;
    h[6] += g;
    h[7] += hh;
}

unsigned int *ComputeSHA256(const unsigned char *data, int dataSize)
{
    static uint32_t h[8];
    if (!data && dataSize > 0) {
        log_msg(LOG_WARNING, "SYSTEM: ComputeSHA256: invalid input");
        memset(h, 0, sizeof(h));
        return h;
    }
    if (dataSize < 0) dataSize = 0;
    h[0] = 0x6a09e667u;
    h[1] = 0xbb67ae85u;
    h[2] = 0x3c6ef372u;
    h[3] = 0xa54ff53au;
    h[4] = 0x510e527fu;
    h[5] = 0x9b05688cu;
    h[6] = 0x1f83d9abu;
    h[7] = 0x5be0cd19u;
    int full = dataSize / 64;
    for (int i = 0; i < full; i++) sha256_block(h, data + i * 64);
    unsigned char tail[128];
    memset(tail, 0, sizeof(tail));
    int rem = dataSize % 64;
    if (rem > 0) memcpy(tail, data + full * 64, (size_t)rem);
    tail[rem] = 0x80;
    int tailLen = (rem < 56) ? 64 : 128;
    uint64_t bits = (uint64_t)dataSize * 8ull;
    for (int i = 0; i < 8; i++) {
        tail[tailLen - 8 + i] = (unsigned char)(bits >> (56 - 8 * i));
    }
    sha256_block(h, tail);
    if (tailLen == 128) sha256_block(h, tail + 64);
    return h;
}

/* ---- ExportDataAsCode (raylib DataAsCode exporter v1.0) ---- */

bool ExportDataAsCode(const unsigned char *data, int dataSize, const char *fileName)
{
    if (!data || dataSize <= 0 || !fileName) {
        log_msg(LOG_WARNING, "FILEIO: ExportDataAsCode: invalid input");
        return false;
    }
    size_t cap = (size_t)dataSize * 6u + 2000u;
    if (cap > 0x7FFFFFFFu) return false;
    char *txt = (char *)MemAlloc((unsigned int)cap);
    if (!txt) return false;

    char varFileName[256] = { 0 };
    snprintf(varFileName, sizeof(varFileName), "%s", GetFileNameWithoutExt(fileName));
    for (int i = 0; varFileName[i] != '\0'; i++) {
        char c = varFileName[i];
        if (c >= 'a' && c <= 'z') {
            varFileName[i] = (char)(c - 32);
        } else if (c == '.' || c == '-' || c == '?' || c == '!' || c == '+') {
            varFileName[i] = '_';
        }
    }

    size_t off = 0;
    int w = snprintf(txt + off, cap - off,
        "////////////////////////////////////////////////////////////////////////////////////////\n"
        "//                                                                                    //\n"
        "// DataAsCode exporter v1.0 - Raw data exported as an array of bytes                  //\n"
        "//                                                                                    //\n"
        "// more info and bugs-report:  github.com/raysan5/raylib                              //\n"
        "// feedback and support:       ray[at]raylib.com                                      //\n"
        "//                                                                                    //\n"
        "// Copyright (c) 2022-2026 Ramon Santamaria (@raysan5)                                //\n"
        "//                                                                                    //\n"
        "////////////////////////////////////////////////////////////////////////////////////////\n\n");
    if (w < 0 || (size_t)w >= cap - off) {
        MemFree(txt);
        return false;
    }
    off += (size_t)w;
    w = snprintf(txt + off, cap - off, "#define %s_DATA_SIZE     %i\n\n", varFileName, dataSize);
    if (w < 0 || (size_t)w >= cap - off) {
        MemFree(txt);
        return false;
    }
    off += (size_t)w;
    w = snprintf(txt + off, cap - off, "static unsigned char %s_DATA[%s_DATA_SIZE] = { ",
                 varFileName, varFileName);
    if (w < 0 || (size_t)w >= cap - off) {
        MemFree(txt);
        return false;
    }
    off += (size_t)w;
    for (int i = 0; i < dataSize - 1; i++) {
        w = snprintf(txt + off, cap - off, (i % 20 == 0) ? "0x%x,\n" : "0x%x, ", data[i]);
        if (w < 0 || (size_t)w >= cap - off) {
            MemFree(txt);
            return false;
        }
        off += (size_t)w;
    }
    w = snprintf(txt + off, cap - off, "0x%x };\n", data[dataSize - 1]);
    if (w < 0 || (size_t)w >= cap - off) {
        MemFree(txt);
        return false;
    }
    bool result = SaveFileText(fileName, txt);
    MemFree(txt);
    if (result) log_msg(LOG_INFO, "FILEIO: [%s] Data as code exported successfully", fileName);
    else log_msg(LOG_WARNING, "FILEIO: [%s] Failed to export data as code", fileName);
    return result;
}
