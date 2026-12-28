# Sprint 29 — Automation, VR stereo, PSP platform functions and raylib 6.5-dev parity

> Status: planned (2026-12-28; readiness-reviewed 2026-12-28) · Depends on: S28
> (v2.5.0) · Deliverable: final 21 raylib 6.5-dev functions and 4 types
> (automation events, VR stereo config/mode and the 9 `PSP_*` platform functions)
> with documented Vita semantics, a complete 630/630 function + 56/56 type
> compatibility ledger, verified raylib 3D/parity examples on hardware, released as
> additive minor **v2.6.0** ("raylib 6.5-dev surface parity")

## Goal

Close the last gaps in the raylib 6.5-dev ledger so every RLAPI function and every
baseline type exists in `include/raylib.h` with the matching signature, and the
public API is fully documented and hardware-validated. Add automation event
recording/replay, VR stereo device/config + side-by-side stereo mode, and the
`PSP_*` platform functions with explicit, tested Vita mappings.

Deliver exactly these baseline signatures (21 functions):

- **Automation (8):** `LoadAutomationEventList`, `UnloadAutomationEventList`,
  `ExportAutomationEventList`, `SetAutomationEventList`,
  `SetAutomationEventBaseFrame`, `StartAutomationEventRecording`,
  `StopAutomationEventRecording`, `PlayAutomationEvent`.
- **VR stereo (4):** `LoadVrStereoConfig`, `UnloadVrStereoConfig`,
  `BeginVrStereoMode`, `EndVrStereoMode`.
- **PSP platform compatibility (9):** `PSP_ClearDepthRegion`,
  `PSP_FramebufferHash`, `PSP_GetResidencyStats`, `PSP_GetTextureFormat`,
  `PSP_LoadTextureCooked`, `PSP_SetDepthBias`, `PSP_SetTextureFormat`,
  `PSP_SetVsync`, `PSP_SinCos` (plus the baseline `PSP_TEXTURE_*` constants).

Types added with baseline layout: `AutomationEvent`, `AutomationEventList`,
`VrDeviceInfo`, `VrStereoConfig`.

## Scope / non-goals

- **In scope:** the 21 functions and 4 types above; automation event file/text
  format, frame-indexed recording from the v2d input snapshot into a caller-owned
  `AutomationEventList`, `PlayAutomationEvent` input injection; VR config matrix
  math and side-by-side stereo rendering through the S26 3D pipeline on the
  960×544 screen; documented Vita mapping for all 9 `PSP_*` functions (vsync,
  sincos, framebuffer hash via existing readback, depth bias, depth-region clear,
  texture format state, PSPTCK1 cooked-texture decoding, residency counters); a
  final `raymath.h` parity audit for raylib 3D examples; `examples/raylib_automation`
  (new default VPK); hardware validation; full ledger/docs/stability/skill/release
  updates; `scripts/check_release.sh` green with 630/630 functions and 56/56 types;
  additive minor v2.6.0.
- **Non-goals:** HMD hardware/head tracking, lens distortion shader, VR
  performance beyond the split-screen demo; real PSP hardware formats (PSP
  hardware VRAM residency/queries) beyond documented Vita mappings; GLSL/OpenGL
  shader compatibility; 3D custom user shader source; breaking any 2D/S26–S28 API;
  pixel-identical desktop rendering; new `v2d.h` extensions unless required (keep
  32); solving the LL-055 stall state; rebooting/destroying the console.
- **Scope guard:** additive minor **2.6.0**; host tests 41→43 (`test_automation`,
  `test_vr_psp`; VR matrix/split tests in `test_vr_psp` or `test_3d_camera`);
  documented public functions 665→686; raylib ledger implemented 609/630→630/630,
  absent 21→0 (3D/shaders/VR/automation 12→0; PSP platform 9→0); absent baseline
  types 4→0 (all 56 present); v2d extensions stay 32; default VPKs 51→52; bench
  route windows stay 31; 2D/3D fixed shader counts unchanged unless VR needs a
  small program (then documented in the 3D table, not 2D).

## Baseline and verified survey (2026-12-28)

- **S28 output (dependency):** models/loaders/skeletal animation done; 41 host
  tests; ledger 609/630 implemented, 21 absent (8 automation + 4 VR + 9 PSP),
  types absent 4 (`AutomationEvent`, `AutomationEventList`, `VrDeviceInfo`,
  `VrStereoConfig`); 51 default VPKs, 31 bench windows; 3D pipeline/shaders from
  S26–S28; 2D/Cg custom shader API from S25.
- **Header:** no automation types/functions, no VR types/functions, no `PSP_*`
  functions/constants.
- **raylib 6.5-dev reference facts (pinned source `ea2b90d`):**
  - **Automation:** `MAX_AUTOMATION_EVENTS` is **16384**; `AutomationEventType` is
    an internal enum in `rcore.c` (not declared in `raylib.h`), with 24 values:
    `EVENT_NONE=0`, `INPUT_KEY_UP=1`, `INPUT_KEY_DOWN=2`, `INPUT_KEY_PRESSED=3`,
    `INPUT_KEY_RELEASED=4`, `INPUT_MOUSE_BUTTON_UP=5`, `INPUT_MOUSE_BUTTON_DOWN=6`,
    `INPUT_MOUSE_POSITION=7`, `INPUT_MOUSE_WHEEL_MOTION=8`, `INPUT_GAMEPAD_CONNECT=9`,
    `INPUT_GAMEPAD_DISCONNECT=10`, `INPUT_GAMEPAD_BUTTON_UP=11`,
    `INPUT_GAMEPAD_BUTTON_DOWN=12`, `INPUT_GAMEPAD_AXIS_MOTION=13`,
    `INPUT_TOUCH_UP=14`, `INPUT_TOUCH_DOWN=15`, `INPUT_TOUCH_POSITION=16`,
    `INPUT_GESTURE=17`, `WINDOW_CLOSE=18`, `WINDOW_MAXIMIZE=19`,
    `WINDOW_MINIMIZE=20`, `WINDOW_RESIZE=21`, `ACTION_TAKE_SCREENSHOT=22`,
    `ACTION_SETTARGETFPS=23` (v2d should keep the numeric values compatible and
    document them; do not add an unrequested public enum unless ledger/docs agree).
    `LoadAutomationEventList(NULL)` returns a zero-event list with capacity 16384
    (heap events array); a file is text: header comments, `c <count>`, then lines
    `e <frame> <type> <p0> <p1> <p2> <p3> // Event: <name>`; malformed/truncated
    count is corrected to lines read. `UnloadAutomationEventList` frees events.
    `ExportAutomationEventList` writes the text format (header comments, `c`, `e`
    lines with type names, invalid types coerced to 0) and returns bool.
    `SetAutomationEventList` stores a caller-owned pointer; `SetAutomationEventBaseFrame`
    sets the frame counter; `Start/StopAutomationEventRecording` toggle the flag.
    Recording in raylib occurs from `EndDrawing` before `PollInputEvents` and
    records transitions/held states (key up/down, mouse buttons/position/wheel,
    touch up/down/position, gamepad buttons/axis, gesture; window events are
    separate). `PlayAutomationEvent` is ignored while recording; otherwise it
    injects input state transitions (key up/down with key-pressed queue, mouse
    buttons/position/wheel, touch states/positions, gamepad buttons/axis, gesture)
    and performs window actions (close/resize/minimize/etc., screenshot/FPS actions).
  - **VR:** exact `LoadVrStereoConfig(device)` math: `aspect = (hResolution*0.5)/
    vResolution`; `lensShift = (hScreenSize*0.25 - lensSeparationDistance*0.5)/
    hScreenSize`; lens centers `(0.25+lensShift, 0.5)` / `(0.75-lensShift, 0.5)`;
    screen centers `(0.25,0.5)`/`(0.75,0.5)`; `lensRadius = |-1 - 4*lensShift|`;
    `distortionScale = d0 + d1*r² + d2*r⁴ + d3*r⁶`; `scaleIn = (2/0.5,
    2/1/aspect)`; `scale = (0.25/distortionScale, 0.5*aspect/distortionScale)`;
    `fovy = 2*atan2(vScreenSize*0.5*distortionScale, eyeToScreenDistance)`;
    `proj = MatrixPerspective(fovy, aspect, 0.05, 4000)`; `projection[0] =
    proj * MatrixTranslate(4*lensShift, 0, 0)`, `projection[1] = proj *
    MatrixTranslate(-4*lensShift, 0, 0)`; `viewOffset[0] = MatrixTranslate(ipd*0.5,
    0.075, 0.045)`, `viewOffset[1] = MatrixTranslate(-ipd*0.5, 0.075, 0.045)`.
    `BeginVrStereoMode` enables stereo render and sets the two projection/view
    offset matrices; `EndVrStereoMode` disables it; `UnloadVrStereoConfig` is a
    no-op log in raylib. rlgl stereo rendering draws each batch twice with
    viewport `(eye*width/2, 0, width/2, height)`, modelview multiplied by
    `viewOffset[eye]` and projection `projection[eye]`, then restores the full
    viewport.
  - **PSP_*:** `PSP_TEXTURE_*` constants (5650=0, 5551=1, 4444=2, 8888=3, AUTO=4);
    `PSP_SetTextureFormat`/`PSP_GetTextureFormat` store/query the requested format
    (PSP maps to GU PSM; on Vita map to existing texture uploads or documented
    fallback, `AUTO` default); `PSP_SetVsync(enable)` sets display swap interval;
    `PSP_SinCos` computes sin/cos (libm on non-VFPU); `PSP_SetDepthBias(metres,
    distance)` flushes pending draws and computes depth offset units from the
    physical offset (`units = metres*65535*near*far / ((far-near)*distance²)`,
    clamped ±32767, nonzero request minimum ±2 units) for the next draw;
    `PSP_ClearDepthRegion(x,y,w,h)` clamps the rectangle to the screen, flushes
    pending draws, scissor-clips and clears depth only inside the rectangle (depth
    and colour clear are separate; scissor is restored afterwards);
    `PSP_LoadTextureCooked(path)` loads `PSPTCK1\0` cooked T8/CLUT8 blob (header:
    magic 8, format u8=5 (GU_PSM_T8), levels u8, palette entries u16=256,
    width/height/tbw u16, bytes[8] u32, palette RGBA8888, then per-level swizzled
    T8 indices) and returns a Texture2D (`format = R8G8B8A8`), empty on
    invalid/too-small input; `PSP_GetResidencyStats` fills four PSP VRAM residency
    counters (PSP-only; Vita mapping documented); `PSP_FramebufferHash` is a weak
    symbol in the baseline, returns an FNV-1a hash of the last drawn framebuffer
    (PSP uses 16-bit EDRAM pixels; on Vita use the existing `LoadImageFromScreen`/
    readback path and document the exact pixel input/format; expensive/readback-
    only).
- **Input/file/readback substrate:** `src/core/v2d_input.c` keeps a portable
  frame-guarded snapshot with `key_down`/`key_pressed` bitmaps, `gb_pressed`,
  touch arrays, mouse position/buttons, key queue (`Run`/`GetKeyPressed` etc.); no
  direct automation injection hooks yet — S29 adds internal state setters for
  playback and records transitions from the snapshot. `v2d_file_utils`/`data_utils`
  handle files/text/hash; `v2d_screenshot`/`LoadImageFromScreen` in
  `src/platform/vita/v2d_vita_window.c` use `v2d__gxm_read_screen_rgba`
  (display-queue finish + VMD sync) — reuse for FramebufferHash and avoid file I/O.
  `v2d_set_vblank_interval(vblanks)` exists in `v2d.h` for `PSP_SetVsync` mapping.
- **GXM capabilities:** `sceGxmSetFront/BackDepthBias(ctx, factor, units)`,
  `sceGxmSetRegionClip`, depth write/func, and `SCE_GXM_INDEX_FORMAT_U16/U32` exist
  (no mid-scene clear API; S26 depth-clear design applies to `PSP_ClearDepthRegion`).
- **Examples/tests tooling:** new example requires directory + `src/main.c` +
  `CMakeLists.txt` + `sce_sys` assets and root `CMakeLists.txt` registration;
  tests are explicit `v2d_add_test` entries; `tests/fixtures/make_fixtures.py`
  generates fixtures (`PSPTCK1` test fixture can be generated with the layout above
  and checked in/generated deterministically).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S29-T0 | **Parity audit + Vita semantics matrix (go/no-go per subsystem):** audit raylib 6.5-dev automation event types/format/recording/playback, VR math/stereo rendering, and every `PSP_*` function from the pinned source; design v2d's portable input injection/recording hooks and event-type mapping for keyboard/mouse/touch/gamepad/gestures; verify GXM depth-bias mapping (formula/units/factor), depth-region clear via depth-only pass + region clip/scissor, and framebuffer readback hash cost on hardware; define the PSPTCK1 T8/CLUT8 decode path and texture-format state mapping; record any PSP-only function that will be a documented compatibility mapping/stub (residency counters). | Semantics matrix + exact baseline macro/enum values recorded in recipe draft; GXM depth-bias/depth-region-clear/readback spike result (or fallback) on hardware; PSPTCK1 fixture layout and decode plan verified; go/no-go and documented Vita mapping for every PSP function before headers change | planned |
| S29-T1 | **Automation events:** add `AutomationEvent`, `AutomationEventList` types + constants (`MAX_AUTOMATION_EVENTS=16384`, internal event-type values matching baseline 0..23 documented); implement `LoadAutomationEventList`, `UnloadAutomationEventList`, `ExportAutomationEventList`, `SetAutomationEventList`, `SetAutomationEventBaseFrame`, `StartAutomationEventRecording`, `StopAutomationEventRecording`, `PlayAutomationEvent`; text load/export matching raylib's format (header comments, `c <count>`, `e <frame> <type> <p0..p3> // Event: <name>`) with quoted/robust parsing, capacity/truncation/type coercion; record input transitions from the v2d frame-guarded snapshot into the caller's list (no allocation beyond the list; base-frame offset; stop at capacity); add portable input injection hooks so `PlayAutomationEvent` updates key/gamepad/touch/mouse/gesture state and key queue, is ignored while recording, and supports the window/action events as documented (safe no-op/window actions on Vita); support `NULL`/empty list safely. | `test_automation` verifies types/layouts/constants, golden load/export text, malformed/truncated handling, base-frame offset, capacity/overflow, deterministic record→replay input state transitions, `PlayAutomationEvent` recording guard, and zero frame-path malloc/locks; host tests green | planned |
| S29-T2 | **VR stereo config and stereo mode:** add `VrDeviceInfo`, `VrStereoConfig` types; implement `LoadVrStereoConfig`/`UnloadVrStereoConfig` with the exact reference math (aspect, lensShift, lens/screen centers, lensRadius, distortionScale, scaleIn/scale, fovy via atan2f, projection = MatrixPerspective × translate ±4×lensShift, viewOffset = translate ±ipd/2, 0.075, 0.045; `UnloadVrStereoConfig` no-op log); implement `BeginVrStereoMode`/`EndVrStereoMode` rendering each 3D eye into a 480×544 viewport (`(eye*width/2, 0, width/2, height)`), applying `modelview * viewOffset[eye]` and `projection[eye]` through the S26 3D pipeline, and restoring full viewport/state on End; invalid config/device safe (warn/zero config). Document no HMD/lens distortion shader/head tracking (matches rlgl's split-screen stereo matrix approach). | `test_vr_psp` (or `test_3d_camera` extension) covers config matrix golden values, viewport split math, state restoration and invalid config; hardware VR demo shows side-by-side valid stereo images with pixel probes (left/right differ by view offset) and clean shutdown; no 2D regressions; zero frame allocations | planned |
| S29-T3 | **`PSP_*` platform functions:** add baseline `PSP_TEXTURE_*` constants and implement `PSP_GetTextureFormat`/`PSP_SetTextureFormat` (state round-trip, AUTO default; map 8888/AUTO to RGBA8 upload and document/handle 5650/5551/4444 fallback), `PSP_SetVsync`↔`v2d_set_vblank_interval`, `PSP_SinCos`→libm, `PSP_SetDepthBias` (flush 3D batch, compute depth units from physical offset/projection near/far, apply GXM depth bias for next draw and reset), `PSP_ClearDepthRegion` (clamp rectangle, flush 3D batch, depth-only clear clipped to region via depth pass + `sceGxmSetRegionClip`/scissor, restore), `PSP_LoadTextureCooked` (decode `PSPTCK1\0` T8/CLUT8 header/palette/swizzled levels to RGBA8 image/texture; invalid/short/unsupported returns empty texture + warning), `PSP_GetResidencyStats` (pointer-safe documented zero/compat counters), `PSP_FramebufferHash` (weak baseline declaration; FNV-1a over framebuffer readback pixels via existing readback path; deterministic, no file I/O; document cost/format). | `test_psp_platform` covers constants/signatures, format state round-trip, sincos, vsync mapping, depth bias unit math/next-draw scoping, depth-region-clear clamping/clipping, cooked-texture fixture pixels/hash + malformed rejection, residency null-safety, deterministic framebuffer hash; host tests green and no 2D/3D/RT/frame-alloc regressions; hardware probes for depth bias/region clear/readback hash | planned |
| S29-T4 | **Raymath/examples parity, hardware validation and release:** finish any `raymath.h` 3D helpers needed by raylib 3D examples and run a representative raylib 6.5-dev 3D example compile/smoke matrix (shapes, mesh, model loading, animation, automation); add `examples/raylib_automation` (new directory + `src/main.c` + `CMakeLists.txt` + `sce_sys`, root `CMakeLists.txt` registration; record/replay demo with deterministic screenshot/hash checks; default VPK); hardware validation with device/fw/clocks/build id, clean shutdown, no new core dumps; regenerate ledger to **630/630 implemented, 0 absent, 56/56 types**; update `docs/api.md` (686 documented public functions, 3D/automation/VR/PSP semantics + PSP mapping table), `docs/api-stability.md` (v2.6 defines the full raylib 6.5-dev surface; GLSL/compute/geometry remain out of scope), recipe `raylib-3d-parity-automation-vr-psp.md`, LL entries, skill draft + installed skill, release notes v2.6.0, tag `v2.6`; run `scripts/check_release.sh` and publish. | Host 43/43, docs/ledger green (630/630, 0 absent, 56 types), 52 default VPKs (0/0), 31 bench route windows, hardware probes/screenshots/clean shutdown, example matrix compile/smoke results, `check_release.sh` green, release tag `v2.6` | planned |

## Exit criteria

- All 630 raylib 6.5-dev RLAPI functions and all 56 baseline types declared with
  matching signatures (`raylib-compat-ledger.md` 630/630, 0 absent, 0 type deltas;
  documented public functions 686; v2d extensions 32).
- Automation record/replay, VR config/stereo mode and all `PSP_*` mappings behave
  as documented and are covered by host tests + hardware probes.
- 2D, 3D, S25 custom Cg, audio, input, files, RT and effects behavior remain green;
  host 43/43, GXM mock and zero frame allocations pass; no `sceGxmFinish` in loop.
- Hardware validation recorded: example probes/screenshots, clean shutdown, no new
  core dumps; `scripts/check_release.sh` green; 52 default VPKs (0/0).
- Docs, ledger, stability, recipes, LL, skill, release notes updated; version 2.6.0
  and tag `v2.6`.

## Lessons and recipes

- New recipe: `docs/recipes/raylib-3d-parity-automation-vr-psp.md` (automation event
  format/recording/playback, VR matrix/split-screen, PSP_* Vita mapping table,
  depth bias/region clear/readback hash, PSPTCK1 decode, parity validation matrix).
- Add `LL-NNN` lessons for measured automation/VR/readback/depth-bias behaviour and
  any PSP-mapping edge cases.
- Update `docs/skill/psvitadeveloper/` with the final 3D/parity findings and re-sync
  the installed user skill.

## Notes

- The 9 `PSP_*` functions exist in the raylib 6.5-dev baseline but are PSP-specific.
  On Vita every one gets a baseline signature and an explicit, documented mapping
  (or safe PSP-only compatibility stub with one warning); the ledger counts them as
  implemented when declared with the baseline signature and documented contract.
- `PSP_LoadTextureCooked`: implement PSPTCK1 T8/CLUT8 decoding (header/palette/
  unswizzle → RGBA8 upload) rather than a blind stub; reject malformed/unsupported
  blobs safely. `PSP_ClearDepthRegion`/`PSP_SetDepthBias` use the S26 depth-clear
  and GXM depth-bias facilities; flush pending 3D work before applying.
- VR on Vita has no HMD; implement raylib's stereo simulator math and side-by-side
  480×544 eye viewports (matching rlgl's per-eye viewport/modelview×viewOffset/
  projection behavior); document the omitted HMD/head tracking/lens distortion.
- Automation event type values are internal to raylib's header; keep the numeric
  values compatible and document them in `docs/api.md` so .rae-style lists
  round-trip; record input transitions from `v2d_input.c` with injection hooks.
- This sprint does not promise GLSL/OpenGL shader compatibility or custom 3D
  user shader source; raylib 6.5-dev function/type parity is the completion bar.
- Never send VitaCompanion `reboot`/`destroy`; record device/firmware/clocks/build
  id with every measurement.
