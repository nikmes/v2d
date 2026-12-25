#include <stdio.h>
#include <string.h>

#include "v2d.h"

int main(void)
{
    const char *ver = v2d_version();
    const char *bid = v2d_build_id();
    if (!ver || strcmp(ver, V2D_VERSION_STRING) != 0) {
        fprintf(stderr, "bad version: %s\n", ver ? ver : "(null)");
        return 1;
    }
    if (!bid || bid[0] == '\0') {
        fprintf(stderr, "bad build id\n");
        return 1;
    }
    printf("v2d %s (%s)\n", ver, bid);
    return 0;
}
