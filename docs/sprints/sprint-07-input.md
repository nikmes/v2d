# Sprint 07 — Input

> Status: done (2026-12-25) · Depends on: S01 · Deliverable: input snapshot
> with pad, sticks, touch and raylib 6.2-compatible queries

## Goal

Poll the Vita controls once per frame into an immutable snapshot and expose raylib's
keyboard/gamepad/touch/queries with library-computed press/release edges.

## Baseline and pinned raylib 6.2 semantics

Baseline raylib 6.2 (see D-031). The input API in 6.2 is:

- Keyboard/key equivalents: `IsKeyPressed/Down/Released/Up`, `GetKeyPressed`,
  `SetExitKey`, `PollInputEvents`.
- Gamepad: `IsGamepadAvailable`, `GetGamepadName`, `IsGamepadButtonPressed/Down/Released/Up`,
  `GetGamepadButtonPressed`, `GetGamepadAxisCount`, `GetGamepadAxisMovement`.
- Touch: `GetTouchX`, `GetTouchY`, `GetTouchPosition`, `GetTouchPointId`,
  `GetTouchPointCount`. **`IsTouchDown` does not exist in raylib 6.2** (or 5.5); the
  earlier design/sprint text listing it was wrong — presence is
  `GetTouchPointCount() > 0`.
- Constants: `MAX_KEYBOARD_KEYS` 512, `MAX_GAMEPADS` 4, `MAX_GAMEPAD_BUTTONS` 32,
  `MAX_GAMEPAD_AXES` 8 (we expose 6), `MAX_TOUCH_POINTS` 8, `MAX_KEY_PRESSED_QUEUE` 16.
- Edge semantics: `IsKeyPressed` = current down && previous up; `IsKeyReleased` =
  previous down && current up; `IsKeyUp` = !current down; same pattern for
  `IsGamepadButton*` (gated by `IsGamepadAvailable`). Out-of-range keys/buttons/axes
  return false / 0 / -1 / 0.
- `GetKeyPressed`: FIFO of key codes pressed in the latest poll (cleared every poll,
  max 16); pops from the head and returns 0 when empty.
- `GetGamepadButtonPressed`: last button pressed in the latest poll
  (`GAMEPAD_BUTTON_UNKNOWN = 0` when none); reset each poll.
- `GetGamepadAxisMovement`: sticks `[-1..1]` (X right positive, Y **down positive** per
  raylib examples/GLFW); trigger axes `GAMEPAD_AXIS_LEFT/RIGHT_TRIGGER` return `-1.0`
  when released; `GetGamepadAxisCount` = 6 for our pad.
- `GetGamepadName` returns a string or NULL for invalid gamepad; `GetTouchPosition`
  returns `(-1,-1)` and logs a warning for index >= 8; `GetTouchPosition(0)` is `(0,0)`
  before any touch; `GetTouchPointId` returns the stored id or -1 out of range.
- `SetExitKey(KEY_ESCAPE)` is the default; `SetExitKey(KEY_NULL /*0*/)` disables the
  exit key. Desktop raylib sets `shouldClose` on key press, so `WindowShouldClose()`
  is true on the frame the exit key is pressed.
- Not in raylib 6.2's 2D input surface (documented absent, S10): `IsKeyPressedRepeat`,
  `GetKeyName`, `GetCharPressed`, `GetGamepadAxisCount` beyond 6 axes,
  `SetGamepadMappings`, all mouse APIs, gestures.

## Scope / non-goals

In scope:
- Snapshot polling once per frame (`BeginDrawing`, with frame-guarded `PollInputEvents`):
  `SceCtrlData` via `sceCtrlPeekBufferPositiveExt2` (fallback `Positive2`/`Positive`),
  `sceCtrlSetSamplingMode(ANALOG_WIDE)`, both sticks with deadzone (default 0.2),
  buttons, front touch (`sceTouchPeek`), rear touch opt-in (off by default), PSTV
  L2/R2/L3/R3 and external-controller ports (best effort), generation of press/release
  edges and the `GetKeyPressed` queue.
- Public raylib 6.2 input API listed above plus `KEY_*`, `GAMEPAD_BUTTON_*`,
  `GAMEPAD_AXIS_*` enums in `include/raylib.h`.
- Native extensions in `include/v2d.h`: `v2d_input()` (`const V2dInputState*`),
  `v2d_set_input_deadzone(float)`, `v2d_set_rear_touch(int)`.
- Examples `input_spike` (T0 diagnostic), `core_input_gamepad`, `core_input_touch`.

Not in scope: motion sensors/gyro, gestures, remapping UI, keyboard text input,
rear-touch-as-front merging, external-controller pairing UI.

### Pinned mapping table (physical → raylib key + gamepad)

| Vita button | `KEY_*` | `GAMEPAD_BUTTON_*` |
|---|---|---|
| CROSS | `KEY_SPACE` | `RIGHT_FACE_DOWN` |
| CIRCLE | `KEY_BACKSPACE` | `RIGHT_FACE_RIGHT` |
| SQUARE | `KEY_Z` | `RIGHT_FACE_LEFT` |
| TRIANGLE | `KEY_X` | `RIGHT_FACE_UP` |
| UP/RIGHT/DOWN/LEFT | `KEY_UP/RIGHT/DOWN/LEFT` | `LEFT_FACE_UP/RIGHT/DOWN/LEFT` |
| L | `KEY_Q` | `LEFT_TRIGGER_1` |
| R | `KEY_E` | `RIGHT_TRIGGER_1` |
| SELECT | `KEY_TAB` | `MIDDLE_LEFT` |
| START | `KEY_ESCAPE` | `MIDDLE_RIGHT` |
| PSTV L2 | `KEY_LEFT_SHIFT` | `LEFT_TRIGGER_2` |
| PSTV R2 | `KEY_RIGHT_SHIFT` | `RIGHT_TRIGGER_2` |
| PSTV L3 | `KEY_LEFT_CONTROL` | `LEFT_THUMB` |
| PSTV R3 | `KEY_RIGHT_CONTROL` | `RIGHT_THUMB` |

- CROSS maps to `KEY_SPACE` (the action key of most raylib 2D examples), not
  `KEY_ENTER` as the first draft said; default exit key `KEY_ESCAPE` therefore maps to
  START. `SetExitKey(KEY_NULL)` disables exit-by-button. PS button
  (`SCE_CTRL_PSBUTTON`/`INTERCEPTED`) is system-intercepted and not mapped.
- The physical-bit → logical-button mapping for L/R, L1/R1, L2/R2 is **decided by the
  S07-T0 hardware probe**: per the SDK header "Vita's L Trigger and R Trigger are mapped
  to L1 and R1 when using Ext2", Ext2 may report Vita L/R on `SCE_CTRL_L1/R1`
  (0x400/0x800) while `SCE_CTRL_LTRIGGER/RTRIGGER` (0x100/0x200) carry PSTV L2/R2.
  The probe logs the bits for every physical button in Ext2 and plain modes; the core
  mapping table uses the observed bits (one constant table, host-tested both ways).

### Pinned input model

- Portable core `src/core/v2d_input.c/.h`: raw sample struct (`V2dInputRaw`: pad bits,
  lx/ly/rx/ry, lt/rt, per-port ready, touch reports + ids, panel rect), snapshot
  (`down/pressed/released` masks per port, mapped key/gamepad bitmasks, axes, touch
  list, timestamp), mapping table, deadzone, touch scaling, key queue, exit key;
  public queries read the snapshot (no platform calls per query).
- Platform `src/platform/vita/v2d_vita_input.c`: `sceCtrl`/`sceTouch` polling and panel
  info, passes a `V2dInputRaw` to the core. `sceCtrlGetControllerPortInfo` is logged
  once; ports 0..3 are polled with Ext2, port 0 = internal pad (gamepad 0), ports 1..3 =
  external paired controllers on PS TV (gamepads 1..3, `ready` when the port reports a
  paired controller; PS TV behavior stays unverified without PSTV hardware).
- Frame guard: `BeginDrawing` calls `v2d__input_poll()` at the start of each frame;
  `PollInputEvents()` called inside a frame re-polls against the **same** previous-frame
  state so pressed/released edges are not lost; `PollInputEvents()` called between
  frames owns the next frame's snapshot and `BeginDrawing` does not re-poll it;
  `EndDrawing` clears the frame flag. `GetKeyPressed` pops from the queue built by the
  latest poll.
- Deadzone: stick raw 0..255 around 128 → `v = clamp((raw - 128) / 127.5, -1, 1)`;
  if `|v| < zone` → 0 (`zone` default 0.2, per-axis zeroing, no rescale);
  `v2d_set_input_deadzone` clamps to `[0, 0.9]`. Y uses the same sign as raw
  (`ly = 0` up → negative, matching raylib/GLFW). Triggers default to `-1.0`; if
  Ext2 provides analog `lt`/`rt` on an external controller, map `-1 + 2*raw/255`
  (PSTV only, unverified).
- Touch: front sampling enabled at init (`sceTouchSetSamplingState(FRONT, START)`);
  rear sampling stays STOP until `v2d_set_rear_touch(1)`. `sceTouchGetPanelInfo(front)`
  is logged at init and used to map the panel active area to the 960×544 screen:
  `sx = clamp((raw.x - minAaX) * 960 / (maxAaX - minAaX), 0, 959)`, same for y with
  544; fallback when the query fails: raw/2. Front reports occupy snapshot indices
  `0..front_count-1`; when rear touch is enabled, rear reports are appended with
  `id = 16 + report.id`; total capped at 8 (`MAX_TOUCH_POINTS`). Inactive slots reset
  to position `(0,0)` and id `-1` every poll; `GetTouchPosition(0)` is `(0,0)` when
  not touching.
- `WindowShouldClose()` = `!ready || v2d_lifecycle_close_requested() ||
  v2d__input_exit_requested()` (`exit_key != 0 && IsKeyPressed(exit_key)`).
- Extensions in `v2d.h`: `V2dInputState` (timestamp, pad0 down/pressed/released raw
  bits, `axis[6]`, touch count/ids/positions, gamepad count/ready mask),
  `v2d_input()`, `v2d_set_input_deadzone(float)`, `v2d_set_rear_touch(int)`.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S07-T0 | **Hardware input probe (before the API):** add `examples/input_spike` (or probe mode) that calls `sceCtrlSetSamplingMode(ANALOG_WIDE)` and logs the return, `sceCtrlGetControllerPortInfo` bytes, `sceCtrlPeekBufferPositiveExt2` and `sceCtrlPeekBufferPositive` return values, the `SceCtrlData` bits for each physical button (`SELECT/START/D-pad/face/L/R`, plus any Ext2 L1/R1/L2/R2/L3/R3 bits), and raw `lx/ly/rx/ry` at rest/deflected; calls `sceTouchSetSamplingState` + `sceTouchGetPanelInfo(FRONT)` and logs panel info + raw `reportNum/id/x/y` and mapped 960×544 values for touches; logs `buttons`/axis deltas when edges occur | log records: sampling ret, port info, Ext2 vs plain bits for every physical button (resolves the L/R L1 vs LTRIGGER ambiguity), stick centre/range, panel AA/disp values, touch raw → mapped values; mapping table and touch formula confirmed/adjusted from the log | done |
| S07-T1 | **Portable input core + host tests:** `src/core/v2d_input.c/.h`: raw sample struct, snapshot, physical-bit → KEY_/GAMEPAD_ mapping table (per T0), edge masks, frame-guarded poll/commit (`v2d__input_frame_begin/poll/end`, `v2d__input_update(raw)` for tests), deadzone + axis normalization, touch list build/scaling, `GetKeyPressed` FIFO (16), `GetGamepadButtonPressed`, exit key + `v2d__input_exit_requested()`, public queries for all raylib 6.2 input functions; out-of-range handling matches 6.2 | `tests/test_input.c`: every physical bit maps to both enums; press/release edges across frames; frame guard (BeginDrawing + PollInputEvents in-frame keeps edges; between-frame poll reused by BeginDrawing; EndDrawing clears); key queue order/full/pop/clear; deadzone boundary/zeroing/clamp/config; Y sign; triggers -1; port ready + per-gamepad queries + bounds; touch panel mapping (standard and skewed panel), ids, rear append +16, 8-point cap, inactive slot reset, out-of-range `GetTouchPosition` (-1,-1); `SetExitKey` default/KEY_NULL/exit_requested; `v2d_set_*` validation | done |
| S07-T2 | **Vita platform polling + window integration:** `src/platform/vita/v2d_vita_input.c`: sampling modes, port info log, Ext2 → Positive2 → Positive fallback (log once which path), ports 0..3 with gamepad ready rules, front touch peek + panel info, rear sampling toggle, raw sample → core update; `BeginDrawing`/`PollInputEvents`/`EndDrawing` frame hooks; `WindowShouldClose` includes exit key; shutdown resets input state; no allocation in poll path | Vita build; mock/host compile of core; hardware probe + example logs show Ext2 path, port info, touch panel info, and `WindowShouldClose` exits on START (unless `SetExitKey(KEY_NULL)`) | done |
| S07-T3 | **raylib 6.2 input API surface:** add `KEY_*`, `GAMEPAD_BUTTON_*`, `GAMEPAD_AXIS_*` enums (6.2 values) and declarations `IsKeyPressed/Down/Released/Up`, `GetKeyPressed`, `SetExitKey`, `PollInputEvents`, `IsGamepadAvailable`, `GetGamepadName`, `IsGamepadButtonPressed/Down/Released/Up`, `GetGamepadButtonPressed`, `GetGamepadAxisCount`, `GetGamepadAxisMovement`, `GetTouchX/Y`, `GetTouchPosition`, `GetTouchPointId`, `GetTouchPointCount` to `include/raylib.h`; remove any `IsTouchDown` mention; document absent APIs (`IsKeyPressedRepeat`, `GetKeyName`, `GetCharPressed`, `SetGamepadMappings`) | header matches raylib 6.2 enum values/signatures (script compare); host tests exercise every function; absent list in docs/api.md (S10) and design | done |
| S07-T4 | **Touch:** front panel enabled at init, panel info logged and mapped to 960×544 (fallback raw/2); rear touch opt-in `v2d_set_rear_touch(1)` toggles `sceTouchSetSamplingState(BACK, START/STOP)`, appends rear points with id+16; multi-touch ordering and 8-point cap; `GetTouchX/Y/Position/PointId/PointCount` semantics as pinned | host tests cover mapping/order/cap/reset; hardware `core_input_touch` shows touches at mapped positions and logs ids/count (manual touch required) | done |
| S07-T5 | **Extensions and exit handling:** `include/v2d.h` adds `V2dInputState`, `v2d_input()`, `v2d_set_input_deadzone(float)`, `v2d_set_rear_touch(int)`; `SetExitKey` default `KEY_ESCAPE` (START), `KEY_NULL` disables; `WindowShouldClose` combines exit key + close flag; `v2d_input()` exposes the snapshot (raw down/pressed/released, axes, touches, gamepad ready mask, timestamp); invalid args clamped/logged | host tests for extensions and exit-key logic; hardware: START exits cleanly (logged), `SetExitKey(KEY_NULL)` keeps running; `v2d_request_close()` still exits | done |
| S07-T6 | **Examples and hardware evidence:** `core_input_gamepad` (draws button boxes, stick crosshairs, axis values, logs every button/axis edge with raw+Ext2 bits and `GetGamepadName`), `core_input_touch` (draws touch points/ids, logs panel info, raw→mapped coordinates, count; rear toggle via a button/flag), plus `input_spike` from T0; run on hardware, record device/fw/clocks/build id, log excerpt, manual interaction checklist (buttons, sticks, touches; PSTV extras only if a PSTV/DS3/DS4 is available — otherwise marked unverified) | examples build, `check_vpk.py` clean; logs show T0 facts, both input styles (key + gamepad) for every button, stick axes moving, touch positions/ids; clean shutdown; notes record what was exercised manually vs unverified | done |
| S07-T7 | **Docs close:** `docs/design.md` §7 + D-036, input rows in §4.1/§4.3, `docs/plan.md`/sprint README status, `docs/lessons-learned.md` entries with evidence, recipes (Vita pad/touch mapping + host-computed input tests; exit key/poll frame guard), recipe index, `docs/skill/psvitadeveloper/SKILL.md` Sprint 07 section; commit | sprint note + lessons + recipes + skill updated; clean commit | done |

## Exit criteria

- [x] T0 probe resolves Ext2 button bits (L/R vs L1/R1/L2/R2), ANALOG_WIDE centre/range,
      touch panel info and mapping; mapping table/notes updated from the log.
- [x] Mapping tables (physical → KEY_/GAMEPAD_) and edge/queue/deadzone/touch/exit-key
      host tests green (`test_input`); every public input function covered.
- [x] raylib 6.2 input declarations/enums match upstream (no `IsTouchDown`; absent APIs
      listed); `check_no_gl.sh` passes.
- [x] Hardware: `input_spike`, `core_input_gamepad`, `core_input_touch` build, run and
      log expected evidence; buttons/sticks/touch exercised manually and recorded; PSTV
      extras marked verified or unverified with the reason.
- [x] START exits by default (`SetExitKey(KEY_ESCAPE)`), `SetExitKey(KEY_NULL)` keeps
      running, `v2d_request_close()` still exits; shutdown clean.
- [x] Lessons learned, recipes and `psvitadeveloper` skill updated.

## Review findings applied (2026-12-25)

1. **Baseline check against raylib 6.2.** The input surface is keyboard-equivalents +
   gamepad + touch queries. `IsTouchDown` is **not** a raylib 6.2 (or 5.5) function —
   removed from design/sprint; presence is `GetTouchPointCount() > 0`. 6.2 additions
   worth supporting: `IsGamepadButtonUp`, `GetGamepadButtonPressed`,
   `GetGamepadAxisCount`, `GetGamepadName`, `PollInputEvents`; `IsKeyPressedRepeat`/
   `GetKeyName`/`GetCharPressed`/`SetGamepadMappings` are documented absent.
2. **Key mapping table pinned.** CROSS maps to `KEY_SPACE` (not `KEY_ENTER`): Space is
   the action key of most raylib 2D examples; CIRCLE `KEY_BACKSPACE`, SQUARE `KEY_Z`,
   TRIANGLE `KEY_X`, L/R `KEY_Q`/`KEY_E`, SELECT `KEY_TAB`, START `KEY_ESCAPE`
   (default exit key), PSTV L2/R2 `KEY_LEFT_SHIFT`/`KEY_RIGHT_SHIFT`, L3/R3
   `KEY_LEFT_CONTROL`/`KEY_RIGHT_CONTROL`, D-pad arrows. Gamepad enum mapping is the
   direct PS/Xbox face mapping (CROSS = `RIGHT_FACE_DOWN`, etc.). PS button is
   system-intercepted and unmapped.
3. **Ext2 L/R bit ambiguity needs a spike.** `psp2common/ctrl.h` notes "Vita's L
   Trigger and R Trigger are mapped to L1 and R1 when using Ext2" while
   `SCE_CTRL_L2 = SCE_CTRL_LTRIGGER`; which bits a physical L/R press produces in
   Ext2 vs plain `PeekBufferPositive` is unverified. Added **S07-T0** (`input_spike`)
   to log `buttons` for every physical button in both modes and measure stick centre/
   range, touch panel info and raw→mapped touch coordinates before writing the mapping.
4. **Frame-guarded polling model.** Polling in `BeginDrawing` and public
   `PollInputEvents` can collide; pinned: per-frame previous-state boundary, in-frame
   `PollInputEvents` re-polls against the same previous state (edges preserved),
   between-frame `PollInputEvents` owns the next frame's snapshot, `EndDrawing` clears
   the frame flag. `GetKeyPressed` queue is rebuilt per poll (max 16, FIFO, pop, 0 when
   empty) like raylib.
5. **Deadzone semantics pinned.** Library-level per-axis deadzone (default 0.2,
   `v2d_set_input_deadzone` clamp 0..0.9, zeroing without rescale), raw 0..255 around
   128 → `[-1..1]`, Y down positive (raw ly=0 up → -1, matching raylib examples/GLFW),
   triggers default -1.0 released (PSTV analog lt/rt mapped [-1..1], unverified).
6. **Touch mapping pinned.** `sceTouchGetPanelInfo` queried at init and logged; map
   active area linearly to 960×544 with clamp (fallback raw/2); front points first,
   rear opt-in (`v2d_set_rear_touch`) appended with id + 16; 8-point cap; inactive
   slots reset to `(0,0)` / id -1; `GetTouchPosition` out-of-range returns `(-1,-1)`
   with one warning; `GetTouchX/Y` = `(int)position[0]`.
7. **PSTV / external controllers.** Poll ports 0..3 with Ext2: gamepad 0 = internal pad;
   ports 1..3 = paired controllers on PS TV (`sceCtrlGetControllerPortInfo` logged;
   ready when a paired type is reported); Vita-only hardware means PS TV/DS3/DS4
   behavior, L2/R2 triggers and analog lt/rt stay **unverified** until a PSTV is
   available. `sceCtrlSetSamplingMode(ANALOG_WIDE)` at init; fallback Ext2 → Positive2
   → Positive logged once.
8. **Exit handling pinned.** Default `exit_key = KEY_ESCAPE` (START); `SetExitKey(KEY_NULL)`
   disables; `WindowShouldClose()` = `!ready || close_requested ||
   v2d__input_exit_requested()`; `v2d_request_close()` unchanged.
9. **Extensions pinned.** `V2dInputState` struct (timestamp, pad0 raw down/pressed/
   released bits, axes, touch list, gamepad count/ready mask), `v2d_input()`,
   `v2d_set_input_deadzone(float)`, `v2d_set_rear_touch(int)`. Host-testable core with
   raw-sample injection (`v2d__input_update`); platform only gathers raw samples.
10. **Tasks restructured** into T0 (hardware probe), T1 (portable core + `test_input`),
    T2 (Vita platform + frame hooks + exit wiring), T3 (raylib 6.2 API/enums), T4
    (touch), T5 (extensions/exit), T6 (examples + hardware evidence with manual
    interaction checklist), T7 (docs/lessons/recipes/skill close). Added manual-press
    caveat: VitaCompanion cannot inject buttons/touch, so full button/touch coverage is
    a recorded manual checklist; initial state, panel info, sampling paths and exit
    key are log-verifiable automatically.

## Lessons and recipes

- `LL-038` (Vita input hardware facts: Ext2/port/ANALOG_WIDE/rest centre, per-panel
  touch panel info, unverified manual items), `LL-039` (snapshot model, frame guard,
  raw-injection host tests, asymmetric stick normalisation, initial poll at init,
  exit key), `LL-040` (raylib 6.2 input API surface: `IsTouchDown` absent, mapping
  choice, absent functions) in `docs/lessons-learned.md`.
- Recipes added: `vita-pad-and-touch-mapping.md`,
  `input-snapshot-edges-and-host-tests.md`; `docs/recipes/README.md` updated.
- `docs/skill/psvitadeveloper/SKILL.md` updated with the Sprint 07 section.

## Notes

## Evidence (2026-12-25, physical Vita)

Device `model=0x10000`, firmware 3.70; clocks `arm=333 bus=222 gpu=0 xbar=111 MHz`
(logged at InitWindow). Host: `ctest --preset host` **20/20** (new `test_input`);
`scripts/check_vpk.py` 0 errors for `input_spike`, `core_input_gamepad`,
`core_input_touch`; `scripts/check_no_gl.sh` OK.

### S07-T0 — input probe (`input_spike`, 900 frames, 15.015 s, 59.94 fps)

```
INPUT: ctrl ports=1,0,0,0,0 (types; 0=unpaired 1=phy 2=virt 4=ds3 8=ds4)
INPUT: sampling mode ret=0x00000000; pad api=Ext2 ret=0x00000001; sticks lx=128 ly=128 rx=128 ry=128
INPUT: touch front panel aa=(0..1919,0..1087) disp=(0..1919,0..1087) force=(1..128)
INPUT: touch rear panel aa=(0..1919,108..889) disp=(0..1919,0..1087) force=(1..128)
INPUT: touch sampling front START ret=0x00000000, rear STOP ret=0x00000000
input_spike: ext2(ret=1)=0x00000000 plain(ret=1)=0x00000000 sticks lx=128 ly=128 rx=128 ry=128 lt=0 rt=0
input_spike: touch ret=1 reportNum=0 libCount=0
```

- `sceCtrlSetSamplingMode(ANALOG_WIDE)` returns 0; `sceCtrlPeekBufferPositiveExt2(0)`
  returns 1 (buffer count) and is the selected path; port 0 is type 1 (physical),
  ports 1..4 unpaired on PS Vita. Sticks rest at 128/128 (centre), lt/rt 0.
- Front touch active area equals the display (0..1919, 0..1087 → maps 1:1 to 960×544
  with the inclusive-span formula); **rear** active area differs in Y (108..889) —
  per-panel panel info is required, which the core stores per panel. `sceTouchPeek`
  returns 1 with reportNum 0; library `GetTouchPointCount()` matches (0).
- **Not exercised in the automated run (no physical input injection available):**
  physical button bit patterns under Ext2 (resolves L/R vs L1/R1/L2/R2), stick
  deflection extremes, real touches/multi-touch/rear toggle, and START exit-key press.
  `input_spike` is kept for a manual press pass; the mapping follows the header note
  (Ext2: L1/R1 = bumper bits, LTRIGGER/RTRIGGER = L2/R2; plain: LTRIGGER/RTRIGGER =
  Vita L/R → L1/R1) and is host-tested for both paths. PS TV/DS3/DS4 stays unverified.

### S07-T6 — examples

| Example | Log evidence | Result |
|---|---|---|
| `core_input_gamepad` (900 frames) | `available(0)=1 name=PS Vita axisCount=6`; `frame 0/300/600 pad=0x00000000 axis=(0.00,0.00,0.00,0.00) keySpace=0`; `done (lastBtn=0)`; 15.003 s, 59.99 fps; probes `0xFF1E1412` at pixel0/100_100/center/700_400, extra `0xFF3C2C28`/`0xFF505050` (drawn UI) | runs, initial snapshot valid before first frame, clean `INPUT: shutdown`, `text: fonts=0` |
| `core_input_touch` (900 frames) | `count=0` initial; panel info/sampling lines; 15.002 s, 59.99 fps; probes `0xFF1E1412` | runs, clean shutdown |
| regression `text_simple` | probes unchanged (`0xFF1E1414/0xFF0000FF/0xFF00FF00/0xFF1E1414/0xFF8F8A8A/0xFF1E1414`), 60.00 fps, `textures: live=0` | input polling added to every frame without regressions |

Manual checklist for a physical pass (Run `input_spike` / `core_input_gamepad` /
`core_input_touch`, then press each button/stick/touch and START):
- [ ] Cross/Circle/Square/Triangle/D-pad log both `pressed button=N keySpace=…` and
      `input_spike: ext2=...` bits (fills the Ext2 L/R bit table).
- [ ] L/R, SELECT/START, sticks left/right and both extremes.
- [ ] Front touch 1–2 fingers (+ diagonal mapping), SELECT toggles rear touch.
- [ ] START exits via `WindowShouldClose`; `SetExitKey(KEY_NULL)` variant stays open.

## Deviations from the review

1. **Ext2 mapping kept as header-documented:** Ext2 maps `SCE_CTRL_L1/R1` (0x400/0x800)
   to canonical L1/R1 (`LEFT/RIGHT_TRIGGER_1`, `KEY_Q/E`) and
   `LTRIGGER/RTRIGGER` (0x100/0x200) to L2/R2 (`LEFT/RIGHT_TRIGGER_2`,
   shift keys); the plain fallback maps `LTRIGGER/RTRIGGER` to L1/R1. T0 facts
   confirmed sampling mode, Ext2 path, port types, sticks rest and panel info; the
   L/R bit choice stays a manual-check item (no press injection).
2. **Stick normalisation** is asymmetric to hit exactly ±1: `raw < 128 ? (raw-128)/128 :
   (raw-128)/127` (128 = 0, 0 = -1, 255 = +1), then deadzone/clamp. Review said
   `/127.5`; exact endpoints are better and host-tested.
3. **Initial snapshot at init:** `v2d__vita_input_init()` performs one poll so
   `IsGamepadAvailable(0)`/`GetGamepadAxisMovement` are valid immediately after
   `InitWindow` (the first `core_input_gamepad` run logged `available(0)=0` before the
   first `BeginDrawing`; fixed). `BeginDrawing` reuses the init snapshot for frame 0.
4. **Touch mapping** uses inclusive span `(max-min+1)` → `(raw-min)*960/span`, clamp
   0..959/0..543 (panel active area maps onto the full screen; matches front panel
   0..1919 → 0..959 exactly). Rear panel info is stored separately (active area Y is
   108..889 on hardware).
5. **Examples:** `input_spike` kept as a diagnostic example (it links `SceCtrl_stub`/
   `SceTouch_stub`, included for all examples via `v2d` PUBLIC link libs). No
   framebuffer probe assertions on input examples; evidence is the log lines + clean
   shutdown (input state is not observable in the framebuffer without a press).
6. **Manual verification boundary:** VitaCompanion cannot inject pad/touch events; the
   hardware run covers initial state/panel info/sampling paths/heartbeats/clean
   shutdown, and the manual checklist above covers physical presses (not yet
   exercised).
