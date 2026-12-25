#include "v2d_log.h"

int v2d_log_level_enabled(int level, int threshold)
{
    if (level == V2D_LOG_NONE) return 0;
    if (threshold == V2D_LOG_NONE) return 0;
    if (threshold < V2D_LOG_ALL) threshold = V2D_LOG_ALL;
    if (threshold > V2D_LOG_NONE) threshold = V2D_LOG_NONE;
    return level >= threshold;
}

const char *v2d_log_level_prefix(int level)
{
    switch (level) {
        case V2D_LOG_TRACE: return "TRACE: ";
        case V2D_LOG_DEBUG: return "DEBUG: ";
        case V2D_LOG_INFO: return "INFO: ";
        case V2D_LOG_WARNING: return "WARNING: ";
        case V2D_LOG_ERROR: return "ERROR: ";
        case V2D_LOG_FATAL: return "FATAL: ";
        default: return "";
    }
}
