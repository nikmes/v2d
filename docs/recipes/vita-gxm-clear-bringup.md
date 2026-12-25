# Recipe — minimal SceGxm clear bring-up

**When:** starting a new GXM app/library frame loop (Sprint 00).

**Prerequisites:** VitaSDK, a display-capable homebrew (title id `XXXXYYYYY`), and the
clear Cg shaders in `shaders/clear_v.cg` + `shaders/clear_f.cg`.

## Steps

1. **Initialise GXM** with a display callback:
   `SceGxmInitializeParams` → `displayQueueMaxPendingCount = 2`, callback that builds a
   `SceDisplayFrameBuf` (pitch 1024, `SCE_DISPLAY_PIXELFORMAT_A8B8G8R8`, 960x544) and
   calls `sceDisplaySetFrameBuf(..., NEXTFRAME)`, then waits
   `sceDisplayWaitVblankStartMulti(vblank_interval)`; `parameterBufferSize = 16 MiB`.
2. **Display buffers:** 3 × `USER_CDRAM_RW` blocks (`4 * 1024 * 544` bytes, 256 KiB
   alignment), `sceGxmMapMemory(READ|WRITE)`, `sceGxmColorSurfaceInit` with
   `SCE_GXM_COLOR_FORMAT_A8B8G8R8` / linear / stride 1024, one `SceGxmSyncObject` each.
3. **Depth surface:** allocate an S8D24 tiled surface in `USER_RW_UNCACHE` (width/height
   rounded to 32), `sceGxmDepthStencilSurfaceInit(..., TILED, stride, mem, NULL)`,
   background depth 1.0, background stencil 0. **Bind it in `sceGxmBeginScene`** — a NULL
   depth surface makes `sceGxmDraw` fail with `0x805B001F` (LL-002).
4. **Rings + context:** one `USER_RW_UNCACHE` block for the default VDM (128 KiB),
   vertex (2 MiB) and fragment (512 KiB) rings, mapped READ|WRITE; a separate 16 KiB
   fragment-USSE ring mapped with `sceGxmMapFragmentUsseMemory`; host memory
   `malloc(SCE_GXM_MINIMUM_CONTEXT_HOST_MEM_SIZE)`; `sceGxmCreateContext`.
5. **Render target:** `SceGxmRenderTargetParams` (960x544, `scenesPerFrame = 1`,
   `SCE_GXM_MULTISAMPLE_NONE`, `driverMemBlock = -1`) → `sceGxmCreateRenderTarget`.
6. **Shader patcher:** 64 KiB `USER_RW_UNCACHE` buffer mapped RW, 64 KiB vertex USSE and
   64 KiB fragment USSE mapped with `sceGxmMap*UsseMemory`, malloc/free host callbacks,
   `sceGxmShaderPatcherCreate`.
7. **Programs:** register the two GXPs (see
   [shacccg-runtime-shader-cache.md](shacccg-runtime-shader-cache.md)); find `aPosition`
   (F32 ×2, stride 8) and create the vertex program; create the fragment program with
   `UCHAR4`, multisample none, blend `NULL`; find `uClearColor`.
8. **Frame:** `sceGxmBeginScene(ctx, 0, rt, NULL, NULL, display_sync[back],
   &color[back], &depth)`; enable viewport
   `sceGxmSetViewport(ctx, w/2, w/2, h/2, -h/2, 0.5, 0.5)`.
9. **Clear draw:** `sceGxmSetCullMode(NONE)`, two-sided disabled, depth write disabled,
   depth func `ALWAYS`, stencil `ALWAYS`; bind VP/FP; reserve the fragment default
   uniform buffer and `sceGxmSetUniformDataF(..., "uClearColor", 4, rgba)`;
   `sceGxmSetVertexStream` with the full-screen triangle `(-1,-1) (3,-1) (-1,3)` and
   indices `0,1,2`; `sceGxmDraw(TRIANGLES, U16, idx, 3)`.
10. **Flip:** `sceGxmEndScene(ctx, NULL, NULL)`; `sceGxmPadHeartbeat`; 
    `sceGxmDisplayQueueAddEntry(sync[front], sync[back], &callback_data)`; rotate
    `front/back` over 3 buffers.
11. **Shutdown:** `sceGxmDisplayQueueFinish`, `sceGxmFinish`, release programs, destroy
    patcher, destroy RT/context, unmap/free all blocks, destroy sync objects,
    `sceGxmTerminate`.

## Verify

- Log shows each init call succeeded and `GXM: ready`.
- `ClearBackground`/draw returns 0.
- Framebuffer check after finish: `sceKernelSyncVMDomain(uid, data, size)` then read a
  pixel; e.g. clear `(0x20,0x60,0xA0,0xFF)` → `0xFFA06020` (AABBGGRR word).
- `check_no_gl.sh` passes; no core dump after exit.

## Pitfalls

- NULL depth surface → `sceGxmDraw` `0x805B001F`, nothing drawn (LL-002).
- `SceShaccCg` needs the allocator set and the option-initializer return ignored
  (LL-001).
- Keep the display callback's `SceDisplayFrameBuf` fields populated on every call
  (`size`, `base`, `pitch`, `pixelformat`, `width`, `height`).

## Code

`src/platform/vita/v2d_vita_gxm.c`, `src/platform/vita/v2d_vita_shader.c`,
`examples/hello_clear/src/main.c`.
