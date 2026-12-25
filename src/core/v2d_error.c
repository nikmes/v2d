#include "v2d_error.h"
#include "v2d.h"

#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static char s_last_error[256];

void v2d__set_last_error(const char *message)
{
    if (!message) {
        s_last_error[0] = '\0';
        return;
    }
    strncpy(s_last_error, message, sizeof(s_last_error) - 1);
    s_last_error[sizeof(s_last_error) - 1] = '\0';
}

void v2d__clear_last_error(void)
{
    s_last_error[0] = '\0';
}

const char *v2d_last_error(void)
{
    return s_last_error;
}
