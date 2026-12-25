#include "raylib.h"

#include <stdlib.h>
#include <string.h>

/* ---- raylib-compatible memory helpers ---- */

void *MemAlloc(unsigned int size)
{
    return calloc(size > 0 ? size : 1, 1);
}

void *MemRealloc(void *ptr, unsigned int size)
{
    return realloc(ptr, size);
}

void MemFree(void *ptr)
{
    free(ptr);
}

/* ---- deterministic PRNG (xorshift64*) ---- */

static unsigned long long s_rng_state = 0x9E3779B97F4A7C15ULL;
static int s_rng_seeded;

static unsigned int rng_next(void)
{
    if (!s_rng_seeded) {
        s_rng_state = 0x9E3779B97F4A7C15ULL;
        s_rng_seeded = 1;
    }
    unsigned long long x = s_rng_state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    s_rng_state = x;
    return (unsigned int)((x * 0x2545F4914F6CDD1DULL) >> 32);
}

void SetRandomSeed(unsigned int seed)
{
    s_rng_state = (unsigned long long)seed + 0x9E3779B97F4A7C15ULL;
    if (s_rng_state == 0ULL) s_rng_state = 1ULL;
    s_rng_seeded = 1;
}

int GetRandomValue(int min, int max)
{
    if (max < min) {
        int tmp = min;
        min = max;
        max = tmp;
    }
    unsigned int span = (unsigned int)((long long)max - (long long)min) + 1u;
    if (span == 0u) return min;
    return min + (int)(rng_next() % span);
}

int *LoadRandomSequence(unsigned int count, int min, int max)
{
    if (count == 0 || max < min) return NULL;
    if ((unsigned long long)count > ((unsigned long long)((long long)max - (long long)min) + 1ULL))
        return NULL;
    int *values = (int *)MemAlloc(count * sizeof(int));
    if (!values) return NULL;
    for (unsigned int i = 0; i < count; i++) {
        int v;
        int tries = 0;
        do {
            v = GetRandomValue(min, max);
            tries++;
            if (tries > 10000) {
                /* fall back to a linear scan to guarantee uniqueness */
                v = min;
                for (unsigned int k = 0; k < i; k++) {
                    if (values[k] == v) {
                        v++;
                        k = (unsigned int)-1;
                    }
                }
                if (v > max) v = max;
                break;
            }
        } while (0);
        int dup = 1;
        while (dup) {
            dup = 0;
            for (unsigned int k = 0; k < i; k++) {
                if (values[k] == v) {
                    dup = 1;
                    v = (v == max) ? min : v + 1;
                    break;
                }
            }
        }
        values[i] = v;
    }
    return values;
}

void UnloadRandomSequence(int *sequence)
{
    MemFree(sequence);
}
