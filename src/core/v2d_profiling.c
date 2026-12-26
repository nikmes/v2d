#include "v2d.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if defined(__vita__)
#include <psp2/kernel/processmgr.h>
#else
#include <time.h>
#endif

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static void prof_log_msg(int level, const char *text)
{
    if (TraceLog) TraceLog(level, "%s", text);
}

static uint64_t prof_now_us(void)
{
#if defined(__vita__)
    return (uint64_t)sceKernelGetProcessTimeWide();
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000ull;
#endif
}

typedef struct V2dProfSpanAcc {
    uint64_t sum_us;
    uint32_t samples;
    uint32_t min_us;
    uint32_t max_us;
    uint32_t last_us;
} V2dProfSpanAcc;

static V2dProfSpanAcc s_acc[V2D_PROF_SPAN_COUNT];
static uint64_t s_start[V2D_PROF_SPAN_COUNT];
static uint32_t s_frame;

void v2d_prof_reset(void)
{
    for (int i = 0; i < V2D_PROF_SPAN_COUNT; i++) {
        __atomic_store_n(&s_acc[i].sum_us, 0ull, __ATOMIC_RELAXED);
        __atomic_store_n(&s_acc[i].samples, 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&s_acc[i].min_us, 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&s_acc[i].max_us, 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&s_acc[i].last_us, 0u, __ATOMIC_RELAXED);
        s_start[i] = 0;
    }
    __atomic_store_n(&s_frame, 0u, __ATOMIC_RELAXED);
}

void v2d_prof_begin(int span)
{
    if (span < 0 || span >= V2D_PROF_SPAN_COUNT) return;
    s_start[span] = prof_now_us();
}

void v2d_prof_end(int span)
{
    if (span < 0 || span >= V2D_PROF_SPAN_COUNT) return;
    uint64_t now = prof_now_us();
    uint64_t start = s_start[span];
    uint64_t elapsed = (now >= start) ? (now - start) : 0ull;
    if (elapsed > 0xFFFFFFFFull) elapsed = 0xFFFFFFFFull;
    uint32_t us = (uint32_t)elapsed;
    V2dProfSpanAcc *a = &s_acc[span];
    uint32_t had = __atomic_load_n(&a->samples, __ATOMIC_RELAXED);
    __atomic_add_fetch(&a->sum_us, elapsed, __ATOMIC_RELAXED);
    __atomic_store_n(&a->last_us, us, __ATOMIC_RELAXED);
    if (had == 0u) {
        __atomic_store_n(&a->min_us, us, __ATOMIC_RELAXED);
        __atomic_store_n(&a->max_us, us, __ATOMIC_RELAXED);
    } else {
        uint32_t cur = __atomic_load_n(&a->min_us, __ATOMIC_RELAXED);
        while (us < cur &&
               !__atomic_compare_exchange_n(&a->min_us, &cur, us, 0, __ATOMIC_RELAXED,
                                            __ATOMIC_RELAXED)) {
        }
        cur = __atomic_load_n(&a->max_us, __ATOMIC_RELAXED);
        while (us > cur &&
               !__atomic_compare_exchange_n(&a->max_us, &cur, us, 0, __ATOMIC_RELAXED,
                                            __ATOMIC_RELAXED)) {
        }
    }
    __atomic_add_fetch(&a->samples, 1u, __ATOMIC_RELAXED);
    if (span == V2D_PROF_SPAN_FRAME) __atomic_add_fetch(&s_frame, 1u, __ATOMIC_RELAXED);
}

void v2d_prof_get_stats(V2dProfStats *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->frame = __atomic_load_n(&s_frame, __ATOMIC_RELAXED);
#if defined(V2D_PROFILING) && V2D_PROFILING
    out->enabled = 1;
#else
    out->enabled = 0;
#endif
    for (int i = 0; i < V2D_PROF_SPAN_COUNT; i++) {
        uint32_t samples = __atomic_load_n(&s_acc[i].samples, __ATOMIC_RELAXED);
        V2dProfSpanStats *d = &out->span[i];
        d->samples = samples;
        if (samples > 0u) {
            uint64_t sum = __atomic_load_n(&s_acc[i].sum_us, __ATOMIC_RELAXED);
            uint64_t avg = sum / (uint64_t)samples;
            if (avg > 0xFFFFFFFFull) avg = 0xFFFFFFFFull;
            d->avg_us = (uint32_t)avg;
            d->last_us = __atomic_load_n(&s_acc[i].last_us, __ATOMIC_RELAXED);
            d->min_us = __atomic_load_n(&s_acc[i].min_us, __ATOMIC_RELAXED);
            d->max_us = __atomic_load_n(&s_acc[i].max_us, __ATOMIC_RELAXED);
        }
    }
}

void v2d_prof_log(void)
{
    V2dProfStats st;
    v2d_prof_get_stats(&st);
    char line[768];
    snprintf(line, sizeof(line),
             "PROF frame=%u enabled=%d samples=%u total_us_avg=%u total_us_max=%u "
             "record_us_avg=%u record_us_max=%u submit_us_avg=%u submit_us_max=%u "
             "wait_us_avg=%u wait_us_max=%u audio_mix_us_avg=%u audio_mix_us_max=%u "
             "audio_decode_us_avg=%u audio_decode_us_max=%u input_us_avg=%u input_us_max=%u "
             "build=%s",
             st.frame, st.enabled, st.span[V2D_PROF_SPAN_FRAME].samples,
             st.span[V2D_PROF_SPAN_FRAME].avg_us, st.span[V2D_PROF_SPAN_FRAME].max_us,
             st.span[V2D_PROF_SPAN_RECORD].avg_us, st.span[V2D_PROF_SPAN_RECORD].max_us,
             st.span[V2D_PROF_SPAN_SUBMIT].avg_us, st.span[V2D_PROF_SPAN_SUBMIT].max_us,
             st.span[V2D_PROF_SPAN_WAIT].avg_us, st.span[V2D_PROF_SPAN_WAIT].max_us,
             st.span[V2D_PROF_SPAN_AUDIO_MIX].avg_us, st.span[V2D_PROF_SPAN_AUDIO_MIX].max_us,
             st.span[V2D_PROF_SPAN_AUDIO_DECODE].avg_us,
             st.span[V2D_PROF_SPAN_AUDIO_DECODE].max_us, st.span[V2D_PROF_SPAN_INPUT].avg_us,
             st.span[V2D_PROF_SPAN_INPUT].max_us, v2d_build_id());
    prof_log_msg(LOG_INFO, line);
}
