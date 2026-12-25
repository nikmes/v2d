#ifndef V2D_LOG_H
#define V2D_LOG_H

/* Values match raylib's TraceLogLevel. */
enum {
    V2D_LOG_ALL = 0,
    V2D_LOG_TRACE = 1,
    V2D_LOG_DEBUG = 2,
    V2D_LOG_INFO = 3,
    V2D_LOG_WARNING = 4,
    V2D_LOG_ERROR = 5,
    V2D_LOG_FATAL = 6,
    V2D_LOG_NONE = 7
};

int v2d_log_level_enabled(int level, int threshold);
const char *v2d_log_level_prefix(int level);

#endif /* V2D_LOG_H */
