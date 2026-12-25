# Recipe: screenshot and screen readback on PS Vita (SceGxm)

**When** an app needs `TakeScreenshot`, `LoadImageFromScreen` or `v2d_screenshot` without
GL readback.

**Steps**

1. Vendor `stb_image_write.h` (public domain/MIT, pin commit, NOTICE) and implement
   `ExportImage`/`ExportImageToMemory` with PNG only.
2. In the GXM platform file add a readback helper called outside a frame:
   ```c
   if (g.in_scene) return -1;                 /* call between EndDrawing/BeginDrawing */
   sceGxmDisplayQueueFinish();                /* drain pending flips (blocking ≤2 frames) */
   sceKernelSyncVMDomain(b->uid, b->data, b->size); /* front display buffer VMD sync */
   /* copy 960 rows × 960 px RGBA8 from the stride-1024 CDRAM surface to a 960-wide buffer */
   ```
   The shutdown probe already used the same queue-finish + VMD-sync sequence to read
   known pixels, so it is a proven path (LL-053).
3. `LoadImageFromScreen()` allocates 960×544 RGBA8 (via `MemAlloc`) and copies the
   readback. `TakeScreenshot(fileName)`: relative names resolve under `v2d_user_dir()`
   (device/absolute paths verbatim), `ExportImage` writes the PNG and logs
   `SCREENSHOT: saved [path] (960x544)`. `v2d_screenshot` is the native alias.
4. Verification on hardware: readback pixel probes + fetch the PNG over FTP and decode
   it host-side (e.g. Python zlib) checking dimensions and known pixels: background at
   `(0,0)` / `(700,400)` and a solid quad at `(480,272)` gave `(18,20,30,255)` and
   `(0,128,255,255)` matching the framebuffer probe `center=0xFFFF8000`.

**Verify** — `native_text_layout` logs `readback 960x544 center=(0,128,255,255)
bg=(18,20,30,255)`, `SCREENSHOT: saved [ux0:data/VITD00001/screenshot.png] (960x544)`,
and the fetched PNG matches; `LoadImageFromScreen` uses the same path.

**Pitfalls** — calling readback inside a frame blocks the render loop (return an error);
`sceGxmDisplayQueueFinish` can take up to two frames, so keep screenshots out of the hot
path; if the PNG is fetched over FTP remember the file is under `ux0:data/<TITLE_ID>/`;
a console-side FPS/plugin overlay is drawn into the display buffer at a fixed top-left
box (present even in untouched `hello_clear`), so choose probes away from it (LL-053).
