#include "v2d.h"

#ifndef V2D_BUILD_ID
#define V2D_BUILD_ID "unknown"
#endif

const char *v2d_version(void)
{
    return V2D_VERSION_STRING;
}

const char *v2d_build_id(void)
{
    return V2D_BUILD_ID;
}
