#include <stdio.h>
#include <string.h>

#include "v2d_log.h"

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
    CHECK(v2d_log_level_enabled(V2D_LOG_TRACE, V2D_LOG_ALL) == 1);
    CHECK(v2d_log_level_enabled(V2D_LOG_DEBUG, V2D_LOG_INFO) == 0);
    CHECK(v2d_log_level_enabled(V2D_LOG_INFO, V2D_LOG_INFO) == 1);
    CHECK(v2d_log_level_enabled(V2D_LOG_WARNING, V2D_LOG_INFO) == 1);
    CHECK(v2d_log_level_enabled(V2D_LOG_ERROR, V2D_LOG_INFO) == 1);
    CHECK(v2d_log_level_enabled(V2D_LOG_FATAL, V2D_LOG_INFO) == 1);
    CHECK(v2d_log_level_enabled(V2D_LOG_INFO, V2D_LOG_NONE) == 0);
    CHECK(v2d_log_level_enabled(V2D_LOG_NONE, V2D_LOG_ALL) == 0);

    CHECK(strcmp(v2d_log_level_prefix(V2D_LOG_TRACE), "TRACE: ") == 0);
    CHECK(strcmp(v2d_log_level_prefix(V2D_LOG_DEBUG), "DEBUG: ") == 0);
    CHECK(strcmp(v2d_log_level_prefix(V2D_LOG_INFO), "INFO: ") == 0);
    CHECK(strcmp(v2d_log_level_prefix(V2D_LOG_WARNING), "WARNING: ") == 0);
    CHECK(strcmp(v2d_log_level_prefix(V2D_LOG_ERROR), "ERROR: ") == 0);
    CHECK(strcmp(v2d_log_level_prefix(V2D_LOG_FATAL), "FATAL: ") == 0);
    CHECK(strcmp(v2d_log_level_prefix(V2D_LOG_ALL), "") == 0);
    CHECK(strcmp(v2d_log_level_prefix(V2D_LOG_NONE), "") == 0);

    if (s_failures) {
        fprintf(stderr, "test_log: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_log: ok\n");
    return 0;
}
