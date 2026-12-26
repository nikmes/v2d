#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "raylib.h"
#include "v2d.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static char s_log[1024];

void TraceLog(int logLevel, const char *text, ...)
{
    (void)logLevel;
    va_list ap;
    va_start(ap, text);
    vsnprintf(s_log, sizeof(s_log), text, ap);
    va_end(ap);
}

int main(void)
{
    V2dProfStats st;
    v2d_prof_get_stats(NULL); /* safe */

    v2d_prof_reset();
    v2d_prof_get_stats(&st);
    CHECK(st.frame == 0);
#if defined(V2D_PROFILING) && V2D_PROFILING
    CHECK(st.enabled == 1);
#else
    CHECK(st.enabled == 0);
#endif
    for (int i = 0; i < V2D_PROF_SPAN_COUNT; i++) {
        CHECK(st.span[i].samples == 0 && st.span[i].avg_us == 0 && st.span[i].max_us == 0);
    }

    /* Invalid spans are ignored. */
    v2d_prof_begin(-1);
    v2d_prof_end(-1);
    v2d_prof_begin(V2D_PROF_SPAN_COUNT);
    v2d_prof_end(V2D_PROF_SPAN_COUNT);

    /* Direct API always records (even when the build has internal spans off). */
    v2d_prof_begin(V2D_PROF_SPAN_FRAME);
    usleep(2000);
    v2d_prof_end(V2D_PROF_SPAN_FRAME);
    v2d_prof_begin(V2D_PROF_SPAN_FRAME);
    usleep(1000);
    v2d_prof_end(V2D_PROF_SPAN_FRAME);
    v2d_prof_get_stats(&st);
    const V2dProfSpanStats *fr = &st.span[V2D_PROF_SPAN_FRAME];
    CHECK(st.frame == 2);
    CHECK(fr->samples == 2);
    CHECK(fr->min_us > 0 && fr->max_us >= fr->min_us);
    CHECK(fr->avg_us >= fr->min_us && fr->avg_us <= fr->max_us);
    CHECK(fr->last_us > 0);
    CHECK(fr->max_us >= 2000);
    CHECK(st.span[V2D_PROF_SPAN_RECORD].samples == 0);

    /* Overlapping spans are tracked independently. */
    v2d_prof_begin(V2D_PROF_SPAN_RECORD);
    usleep(1000);
    v2d_prof_begin(V2D_PROF_SPAN_INPUT);
    usleep(1000);
    v2d_prof_end(V2D_PROF_SPAN_INPUT);
    v2d_prof_end(V2D_PROF_SPAN_RECORD);
    v2d_prof_get_stats(&st);
    CHECK(st.span[V2D_PROF_SPAN_RECORD].samples == 1);
    CHECK(st.span[V2D_PROF_SPAN_INPUT].samples == 1);
    CHECK(st.span[V2D_PROF_SPAN_RECORD].avg_us >= st.span[V2D_PROF_SPAN_INPUT].avg_us);

    /* Macro gating: active only when the build defines V2D_PROFILING=1. */
    uint32_t before = st.span[V2D_PROF_SPAN_AUDIO_MIX].samples;
    V2D_PROF_BEGIN(V2D_PROF_SPAN_AUDIO_MIX);
    usleep(1000);
    V2D_PROF_END(V2D_PROF_SPAN_AUDIO_MIX);
    v2d_prof_get_stats(&st);
#if defined(V2D_PROFILING) && V2D_PROFILING
    CHECK(st.span[V2D_PROF_SPAN_AUDIO_MIX].samples == before + 1u);
#else
    CHECK(st.span[V2D_PROF_SPAN_AUDIO_MIX].samples == before);
#endif

    /* PROF log line carries the pinned keys and build id. */
    s_log[0] = '\0';
    v2d_prof_log();
    CHECK(strstr(s_log, "PROF frame=2 enabled=") != NULL);
    CHECK(strstr(s_log, "samples=2 ") != NULL);
    CHECK(strstr(s_log, "total_us_avg=") != NULL);
    CHECK(strstr(s_log, "total_us_max=") != NULL);
    CHECK(strstr(s_log, "record_us_avg=") != NULL);
    CHECK(strstr(s_log, "submit_us_avg=") != NULL);
    CHECK(strstr(s_log, "wait_us_avg=") != NULL);
    CHECK(strstr(s_log, "audio_mix_us_avg=") != NULL);
    CHECK(strstr(s_log, "audio_decode_us_avg=") != NULL);
    CHECK(strstr(s_log, "input_us_avg=") != NULL);
    CHECK(strstr(s_log, "build=v2d-") != NULL);

    /* Reset clears every span and frame counter. */
    v2d_prof_reset();
    v2d_prof_get_stats(&st);
    CHECK(st.frame == 0);
    for (int i = 0; i < V2D_PROF_SPAN_COUNT; i++) {
        CHECK(st.span[i].samples == 0 && st.span[i].avg_us == 0 && st.span[i].max_us == 0 &&
              st.span[i].min_us == 0 && st.span[i].last_us == 0);
    }

    if (s_failures) {
        fprintf(stderr, "test_profiling: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_profiling: ok\n");
    return 0;
}
