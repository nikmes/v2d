#ifndef V2D_RAYLIB_H
#define V2D_RAYLIB_H

/*
 * raylib-compatible 2D API (Sprint 01 subset).
 * The public names follow raylib; the implementation is native SceGxm.
 */

#include <stdarg.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Color {
    unsigned char r;
    unsigned char g;
    unsigned char b;
    unsigned char a;
} Color;

#define RAYWHITE (Color){ 245, 245, 245, 255 }
#define BLACK   (Color){ 0, 0, 0, 255 }

/* Config flags (raylib values) */
typedef enum {
    FLAG_VSYNC_HINT               = 0x00000040,
    FLAG_FULLSCREEN_MODE          = 0x00000002,
    FLAG_WINDOW_RESIZABLE         = 0x00000004,
    FLAG_WINDOW_UNDECORATED       = 0x00000008,
    FLAG_WINDOW_HIDDEN            = 0x00000080,
    FLAG_WINDOW_MINIMIZED         = 0x00000200,
    FLAG_WINDOW_MAXIMIZED         = 0x00000400,
    FLAG_WINDOW_UNFOCUSED         = 0x00000800,
    FLAG_WINDOW_TOPMOST           = 0x00001000,
    FLAG_WINDOW_ALWAYS_RUN        = 0x00000100,
    FLAG_WINDOW_TRANSPARENT       = 0x00000010,
    FLAG_WINDOW_HIGHDPI           = 0x00002000,
    FLAG_WINDOW_MOUSE_PASSTHROUGH = 0x00004000,
    FLAG_BORDERLESS_WINDOWED_MODE = 0x00008000,
    FLAG_MSAA_4X_HINT             = 0x00000020,
    FLAG_INTERLACED_HINT          = 0x00010000
} ConfigFlags;

/* Trace log levels (raylib values) */
typedef enum {
    LOG_ALL = 0,
    LOG_TRACE,
    LOG_DEBUG,
    LOG_INFO,
    LOG_WARNING,
    LOG_ERROR,
    LOG_FATAL,
    LOG_NONE
} TraceLogLevel;

typedef void (*TraceLogCallback)(int logLevel, const char *text, va_list args);

/* Window and frame */
void InitWindow(int width, int height, const char *title);
void CloseWindow(void);
bool WindowShouldClose(void);
bool IsWindowReady(void);
void SetConfigFlags(unsigned int flags);
void BeginDrawing(void);
void EndDrawing(void);
void ClearBackground(Color color);
void SetTargetFPS(int fps);
int GetFPS(void);
float GetFrameTime(void);
double GetTime(void);
int GetScreenWidth(void);
int GetScreenHeight(void);

/* Logging */
void TraceLog(int logLevel, const char *text, ...);
void SetTraceLogLevel(int logLevel);
void SetTraceLogCallback(TraceLogCallback callback);

/* Files */
unsigned char *LoadFileData(const char *fileName, int *dataSize);
void UnloadFileData(unsigned char *data);
bool SaveFileData(const char *fileName, const void *data, int dataSize);
bool FileExists(const char *fileName);
bool DirectoryExists(const char *dirPath);
int GetFileLength(const char *fileName);

#ifdef __cplusplus
}
#endif

#endif /* V2D_RAYLIB_H */
