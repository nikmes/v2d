# Recipe — Porting a raylib-psp 2D sample to v2d with one shared source tree

**When** — a game/sample already builds for the PSP with raylib-psp (single `main.c` or a
small tree, `Makefile` + PSPSDK) and you want a PS Vita VPK from the **same checkout** and
the **same game source**, keeping the PSP build untouched. Validated by the
`psp_2d_jungle_cave` (Creepy Cavern Crawl) port to v2d 2.2.0 (`VJCV00001`, PCH-1000 fw
3.70): 4712-line single-file game, 60 fps at 960×544, lightmap, OGG music, saves, title
menus, scripted `CAVE_TEST`/`TITLE_TEST`.

**Prerequisites** — VitaSDK (`VITASDK`), v2d 2.2.0 checkout (`V2D_DIR`), Python 3, Ninja,
CMake ≥ 3.20, the user's own `libshacccg.suprx` on the console, VitaCompanion (or another
deploy path). Read `docs/getting-started.md` and the lessons `LL-130`..`LL-133` (§
`docs/lessons-learned.md`).

**Non-negotiable PSP-safety rules**

- Keep the PSP `Makefile` and its targets unchanged. Put all new build files and shims in a
  `vita/` subdirectory of the sample; never add them to the PSP `OBJS`.
- Every edit to shared files (`main.c`, shared headers) is guarded by
  `#if defined(CAVE_VITA)` (Vita) or `#if defined(PLATFORM_PSP)` (PSP). `CAVE_VITA` is
  defined only by the Vita CMake target.
- After the port, the PSP default build must compile with 0 warnings and the PSP-preprocessed
  `main.c` must contain no `CAVE_VITA`/`vita_`/`v2d_` tokens; compare the default PSP
  artifact hash across rebuilds and re-run the PSP scripted test if a PSP lane is available.

## 1. Compatibility survey (before writing code)

1. Prove the raylib surface: `gcc -fsyntax-only -std=c11 -Wall -Wno-unused-function
   -I<v2d>/include -I<sample_dir> -include <shim.h> main.c` with a shim declaring the
   PSP-only helpers. Expect 0 errors/0 warnings if only PSP APIs are missing.
2. List PSP-only symbols to shim: `PSP_SetVsync`, `PSP_SetTextureFormat` + `PSP_TEXTURE_*`,
   `PSP_TextCacheCreate`/`Replay`, `PSP_MODULE_INFO`/`PSP_MAIN_THREAD_ATTR`, platform
   `rlpsp_light2d` (if used), PSP counter wrappers, `psp_selfreport.h`,
   `<pspkernel.h>`/`<psppower.h>` (`scePowerTick`, `scePowerSetClockFrequency`,
   `sceKernelDelayThread`).
3. Check `DrawText` size semantics: raylib-psp and v2d share the `< 10 → 10` clamp and
   `spacing = size/10`, but v2d's default font is a DejaVu subset at base 10 while PSP uses a
   bitmap font — fixed-layout text needs a screenshot check.

## 2. Layout and CMake contract

```
sample/
  Makefile                      # PSP, untouched
  main.c                        # shared; only guarded blocks
  psp_counters.c/.h             # shared header gets a PLATFORM_PSP guard on <GL/gl.h>
  vita/
    CMakeLists.txt              # project; add_subdirectory(${V2D_DIR}); game target; v2d_add_vpk
    CMakePresets.json           # optional
    vita_compat.h/.c            # PSP_* shims, text-cache table, screen camera, save path
    include/platforms/rlpsp_light2d.h   # shadow platform header (if the game includes one)
    rlpsp_light2d_vita.c        # light2d on a v2d RT + blend modes
    psp_counters_vita.c         # same PspCounters* functions on v2d stats
    audio/<track>.ogg           # replacement for XM/MOD assets (see §5)
    sce_sys/                    # indexed LiveArea/icon assets (v2d template)
    README.md                   # build commands, options, asset provenance
```

CMake pinning (see LL-130): `add_compile_definitions(V2D_VITA=1
V2D_TITLE_ID="${GAME_TITLE_ID}")` **before** `add_subdirectory("${V2D_DIR}" ...)` so v2d's
own `v2d_user_dir()`/log paths use the game's title ID; `V2D_BUILD_EXAMPLES OFF`,
`V2D_BUILD_TESTS OFF`; `CAVE_VITA=1` + `FRAMES`/`VSYNC`/game options via
`target_compile_definitions(... PRIVATE)`; link `v2d` + the Sce stub libs (see
`templates/v2d_game/CMakeLists.txt`); `v2d_add_vpk(...)`; add
`-Wl,--defsym=__sce_headroom=0x1000`; include the sample dir, `vita/`, `vita/include`,
the profile/helper headers, and a generated-dir.

## 3. Compatibility shims (`vita/vita_compat.h/.c`)

- `PSP_SetVsync(v)` → `v2d_set_vblank_interval(v ? 1 : 0)`; `PSP_SetTextureFormat` → no-op.
- `PSP_TextCacheCreate(font, text, pos, size, spacing, tint)` → store in a static table;
  `PSP_TextCacheReplay(id)` → `DrawTextEx(...)`; return `-1`/0 on invalid ids.
- `PSP_MODULE_INFO(...)`/`PSP_MAIN_THREAD_ATTR(...)` → declarations, e.g.
  `extern int cave_dummy` (a `((void)0)` macro is invalid at file scope in C — LL-130).
- `<pspkernel.h>`/`<psppower.h>` includes guarded out under `CAVE_VITA`; define empty
  `PSP_POWER_TICK_ALL` only if referenced but not guarded.
- `vita_screen_camera()` → `Camera2D { offset=(0,0), target=(0,0), rotation=0, zoom=2 }`;
  `vita_save_path(buf, n)` → `snprintf(buf, n, "%s/<save>.sav", v2d_user_dir())`.
- `psp_counters_vita.c` implements the same four functions (`Reset`, `Dump`, `SwapCalls`,
  `SwapSeconds`) using `v2d_stats`, `v2d_texture_get_stats`, `v2d_audio_stats`,
  `v2d_memory_stats` (print one `COUNT <tag>` line; `Swap*` 0 unless `V2D_PROFILING=ON`).

## 4. Resolution and pixel-art scaling (480×272 → 960×544)

When the game is authored for a 480×272 logical framebuffer, do **not** switch to a canvas
RT (the lightmap/mid-frame RT pass cannot nest inside it). Double both projections (LL-131):

- Screen-space draws (backdrop, HUD, title, lightmap composite, glow): wrap in
  `BeginMode2D(vita_screen_camera()) ... EndMode2D()`; logical 1 px → 2×2 physical px.
- World camera: `offset=(VW*S, VH*S)`, `zoom=ZOOM*2` (e.g. 4.5 at ZOOM 2.25). With the same
  target every world vertex maps to exactly 2× its PSP position; keep all camera logic,
  margins, snapping, culling and light-position math in logical units.
- v2d's camera applies to every quad (sprites, rotated sprites, `DrawTexturePro`, solid
  rects, gradients and text glyphs), so draw call coordinates stay untouched.
- `BeginTextureMode`/`EndTextureMode` reset the batch camera (`v2d_batch_new_scene()`);
  re-apply the screen camera after any RT pass.
- Verify: 960×544 screenshots ~fully covered; a 1-logical-px border renders 2 physical px;
  world tile/art texel sizes double (12 logical tile → 54 px, art texel → 3 px at ZOOM 2.25).

## 5. PSP-only features

- **Lightmap (`rlpsp_light2d`)** — reimplement the same struct/API (LL-132): RT at
  `logical/downscale` (480×272 ÷ 2 = 240×136), 64×64 white-RGB alpha `(1-d)^2` falloff
  (bilinear, clamp), `ClearBackground(ambient)` with alpha 255 + `BLEND_ADDITIVE` falloff
  quads, `EndTextureMode` → `BeginMode2D(screen_camera)` → `BLEND_MULTIPLIED` full-logical
  RT draw → `EndBlendMode`. v2d's premultiplied textures make ONE/ONE additive
  alpha-weighted (raylib `SRC_ALPHA, ONE` equivalent) and an opaque lightmap times the scene
  exact. One RT switch per frame; never nest. Probe dark vs lit luminance.
- **Audio XM/MOD** — v2d has no XM/MOD decoder (`V2D_MUSIC_MAX_COMPRESSED` 32 MiB; OGG/MP3/
  WAV/QOA only). Embed a rendered OGG of the same track with `embed_blob.py`
  (`--input track.ogg --out generated/audio_data_vita.c --header ... --symbol <name>`,
  `#define <name>_size N`), guard the load with `CAVE_VITA`; keep the PSP XM branch.
  Memory: compressed copy + 16 KiB scratch (`V2D_MUSIC_DECODE_CHUNK` 4096) are newlib-heap
  malloc; the 64 KiB stream ring + sound PCM are in the 4 MiB audio block. WAVs at 22.05 kHz
  load through `dr_wav` (both 16-bit and 8-bit).
- **Saves** — absolute path under `v2d_user_dir()`; relative reads resolve to `app0:`;
  `v2d__ensure_data_dir()` creates `ux0:data/<TITLE>` at `InitWindow`.
- **Lifecycle** — `WindowShouldClose()` in the loop, `CloseWindow()` at the end (exits the
  process), no `while(1)` sleep tick. `SetExitKey(KEY_NULL)` when START is a game button;
  add a guarded quit path (e.g. Circle/Select on the title screen → `v2d_request_close()`).
- **Counters/reporting** — `psp_counters_vita.c` as above; keep the game's stats lines.

## 6. Input

- Call `PollInputEvents()` immediately before the game's input read on Vita (LL-133):
  v2d's frame guard makes it the frame's single poll (edges fresh, `BeginDrawing` skips its
  poll). Keep the game's own deadzone by calling `v2d_set_input_deadzone(0.0f)` after
  `InitWindow`. Verify with a VitaCompanion press pass; hold synthetic action presses
  ≥0.3–0.6 s and confirm via logged game events (a 0.12 s hold was missed once).
- Keep `PSP_SetVsync(VSYNC)` (vblank interval) and compile out `SetTargetFPS(0)` — v2d maps
  fps 0 to uncapped.

## 7. Deterministic cross-device testing

Add an optional `CAVE_FIXED_SEED` compile definition (works on both builds) replacing a
time-derived boot seed:

```c
#if defined(CAVE_FIXED_SEED)
    unsigned int seed = (unsigned int)(CAVE_FIXED_SEED);
#else
    unsigned int seed = (unsigned int)((long long)(GetTime()*1000000.0))*2654435761u;
    seed ^= (unsigned int)(uintptr_t)&seed;
    seed ^= 0xC0FFEE11u;
#endif
    if (seed == 0u) seed = 1u;
```

Build scripted-run variants (`CAVE_TEST`, `TITLE_TEST`, `FRAMES=600/150`) with the same
seed on both platforms and diff the per-frame gameplay/light logs (physics is frame-indexed
and renderer-independent; time-derived stats differ). Optional `CAVE_VITA_SHOTS` hook calls
`v2d_screenshot("<name>.png")` **after** `EndDrawing()` at pinned frames (blocking readback,
saved under `v2d_user_dir()`, 960×544 PNG; never in timing/soak runs).

## 8. Verify (PCH-1000 fw 3.70 checklist)

- `scripts/check_vpk.py build-vita/<name>.vpk` → 0 errors / 0 warnings; `check_no_gl.sh
  build-vita/<name>` → OK; boot log: `v2d … build=…`, `LIGHT2D target … ready=1`,
  `CAVE audio jump=1 coin=1 music=1`, `CAVE lights ready=1 …`, frame logs ~16.6–16.8 ms.
- Clean 600-frame `CAVE_TEST` fixed seed: `STATS avg_ms≈16.65 fps≈60.0`,
  `COUNT … draws/verts/commands/tex_switches/tex_bytes`, `audio_xruns=0`, `shutdown:
  complete`, `textures: live=0`, `render targets: live=0`; unload the atlas if the PSP
  shutdown did not.
- Screenshots: 960×544, ~99% non-black; HUD border 2 px; light pool vs dark luminance probe;
  title/options/credits/high-score/play; completion overlay; second cave.
- Saves: FTP-seed a 2-int save, check `highscore loaded` log + BEST display, clean exit
  rewrites it. Interactive: synthetic Cross/Square/D-pad/stick/Start/Circle presses; Circle on
  title quits cleanly. 300 s soak (18,000 frames) stable fps/memory/audio.
- PSP regression: default + scripted builds 0 warnings; preprocessed PSP source has no Vita
  tokens; default artifact hash stable; scripted PSP log parity when a PSP lane is writable.

## Pitfalls

- `((void)0)` for file-scope module macros fails to compile (LL-130).
- Quoted includes resolve first in the including file's directory: a shared header next to
  `main.c` cannot be shadowed by `-I`; guard its platform includes instead.
- `V2D_TITLE_ID` must be set before `add_subdirectory(v2d)` or logs/saves go to
  `ux0:data/VITD00001` (LL-130).
- `SetTargetFPS(0)` undoes the vblank interval; `SetExitKey(KEY_NULL)` or START quits.
- A `PollInputEvents()` call inside an open frame (between Begin/EndDrawing) is ignored by
  the frame guard; call it before `BeginDrawing` (LL-133).
- Blocking screenshot readback only lowers the fps of that one window; read steady frame
  logs/`STATS` for 60 fps claims.
- PSP lane `host0:` directories may be owned by another user; PSP hardware parity runs may
  need the PSP-side account.
