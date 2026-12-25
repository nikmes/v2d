#include <raylib.h>
#include <v2d.h>

#include <string.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    SetConfigFlags(FLAG_FULLSCREEN_MODE);
    InitWindow(960, 544, "v2d hello_frame");
    if (!IsWindowReady()) return 1;

    SetTargetFPS(60);
    TraceLog(LOG_INFO, "user dir: %s", v2d_user_dir());

    const char *path = "ux0:data/VITD00001/hello_frame.bin";
    const char payload[] = "v2d-file-roundtrip-0123456789";
    int payload_size = (int)sizeof(payload);

    bool saved = SaveFileData(path, payload, payload_size);
    bool exists = FileExists(path);
    int length = GetFileLength(path);
    bool dir_ok = DirectoryExists("ux0:data/VITD00001");

    int loaded_size = 0;
    unsigned char *loaded = LoadFileData(path, &loaded_size);
    bool content_ok = loaded && loaded_size == payload_size &&
                      memcmp(loaded, payload, (size_t)payload_size) == 0;
    if (loaded) UnloadFileData(loaded);

    TraceLog(LOG_INFO, "file roundtrip: save=%d exists=%d len=%d dir=%d load=%d content=%d",
             saved ? 1 : 0, exists ? 1 : 0, length, dir_ok ? 1 : 0, loaded_size,
             content_ok ? 1 : 0);
    TraceLog(LOG_DEBUG, "debug line should not appear at default LOG_INFO");

    for (int frame = 0; frame < 3600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground((Color){ 0x20, 0x60, 0xA0, 0xFF });
        EndDrawing();
    }

    SetTargetFPS(30);
    for (int frame = 0; frame < 300 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground((Color){ 0x20, 0x60, 0xA0, 0xFF });
        EndDrawing();
    }

    v2d_request_close();
    if (!WindowShouldClose()) TraceLog(LOG_ERROR, "close flag not set");
    CloseWindow();
    return 0;
}
