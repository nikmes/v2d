#include <raylib.h>

#include <psp2/kernel/processmgr.h>

unsigned int _newlib_heap_size_user = 32u * 1024u * 1024u;
const unsigned int sceUserMainThreadStackSize = 1u * 1024u * 1024u;

int main(void)
{
    InitWindow(960, 544, "v2d hello_clear");
    if (!IsWindowReady()) return 1;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground((Color){ 0x20, 0x60, 0xA0, 0xFF });
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
