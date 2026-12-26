#include <stdio.h>
#include <string.h>

#include "v2d_path.h"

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
    CHECK(v2d_path_is_device("ux0:data/VITD00001") == 1);
    CHECK(v2d_path_is_device("app0:foo") == 1);
    CHECK(v2d_path_is_device("vita:/x") == 1);
    CHECK(v2d_path_is_device("U0:") == 1);
    CHECK(v2d_path_is_device("foo") == 0);
    CHECK(v2d_path_is_device("a/b:c") == 0);
    CHECK(v2d_path_is_device(":foo") == 0);
    CHECK(v2d_path_is_device("u0/x:") == 0);
    CHECK(v2d_path_is_device("u x:") == 0);
    CHECK(v2d_path_is_device("") == 0);
    CHECK(v2d_path_is_device(NULL) == 0);

    CHECK(v2d_path_is_relative("foo.png") == 1);
    CHECK(v2d_path_is_relative("a/b") == 1);
    CHECK(v2d_path_is_relative("/abs") == 0);
    CHECK(v2d_path_is_relative("ux0:data/x") == 0);
    CHECK(v2d_path_is_relative("") == 0);
    CHECK(v2d_path_is_relative(NULL) == 0);

    char buf[64];
    CHECK(v2d_path_join(buf, sizeof(buf), "ux0:data/VITD00001", "file.bin") == 27);
    CHECK(strcmp(buf, "ux0:data/VITD00001/file.bin") == 0);

    CHECK(v2d_path_join(buf, sizeof(buf), "ux0:data/VITD00001/", "file.bin") == 27);
    CHECK(strcmp(buf, "ux0:data/VITD00001/file.bin") == 0);

    CHECK(v2d_path_join(buf, sizeof(buf), "app0:", "res/a.png") == 15);
    CHECK(strcmp(buf, "app0:/res/a.png") == 0);

    CHECK(v2d_path_join(buf, sizeof(buf), "", "name") == 4);
    CHECK(strcmp(buf, "name") == 0);

    CHECK(v2d_path_join(buf, sizeof(buf), "dir", "") == 3);
    CHECK(strcmp(buf, "dir") == 0);

    CHECK(v2d_path_join(buf, sizeof(buf), "", "") == 0);
    CHECK(strcmp(buf, "") == 0);

    /* Truncation fails and clears the output. */
    CHECK(v2d_path_join(buf, 8, "ux0:data/VITD00001", "file.bin") == 0);
    CHECK(buf[0] == '\0');

    CHECK(v2d_path_join(NULL, 8, "a", "b") == 0);

    /* S16 shared resolution helpers (default policy, no cwd). */
    char rbuf[128];
    CHECK(strcmp(v2d_path_resolve_read("a/b", rbuf, sizeof(rbuf)), "app0:a/b") == 0);
    CHECK(strcmp(v2d_path_resolve_write("a/b", rbuf, sizeof(rbuf)), "ux0:data/V2D/a/b") == 0);
    CHECK(strcmp(v2d_path_resolve_read("ux0:data/x", rbuf, sizeof(rbuf)), "ux0:data/x") == 0);
    CHECK(strcmp(v2d_path_get_cwd(), "app0:/") == 0);
    CHECK(v2d_path_cwd_active() == 0);

    if (s_failures) {
        fprintf(stderr, "test_path: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_path: ok\n");
    return 0;
}
