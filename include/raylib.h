#ifndef V2D_RAYLIB_H
#define V2D_RAYLIB_H

/*
 * raylib-compatible 2D API (Sprint 00 subset).
 * The public names follow raylib; the implementation is native SceGxm.
 */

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

/* Window and frame */
void InitWindow(int width, int height, const char *title);
void CloseWindow(void);
bool WindowShouldClose(void);
bool IsWindowReady(void);
void BeginDrawing(void);
void EndDrawing(void);
void ClearBackground(Color color);
void SetTargetFPS(int fps);
int GetFPS(void);
float GetFrameTime(void);
double GetTime(void);
int GetScreenWidth(void);
int GetScreenHeight(void);

#ifdef __cplusplus
}
#endif

#endif /* V2D_RAYLIB_H */
