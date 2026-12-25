#include <stdio.h>

#include "v2d_lifecycle.h"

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
    v2d_lifecycle_reset();
    CHECK(v2d_lifecycle_close_requested() == 0);
    v2d_lifecycle_request_close();
    CHECK(v2d_lifecycle_close_requested() == 1);
    v2d_lifecycle_request_close();
    CHECK(v2d_lifecycle_close_requested() == 1);
    v2d_lifecycle_reset();
    CHECK(v2d_lifecycle_close_requested() == 0);

    if (s_failures) {
        fprintf(stderr, "test_lifecycle: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_lifecycle: ok\n");
    return 0;
}
