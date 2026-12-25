#include "v2d_lifecycle.h"

static int s_close_requested;

void v2d_lifecycle_reset(void)
{
    s_close_requested = 0;
}

void v2d_lifecycle_request_close(void)
{
    s_close_requested = 1;
}

int v2d_lifecycle_close_requested(void)
{
    return s_close_requested;
}
