# Sprint 17 — Window / input / desktop gaps: touch gestures, virtual mouse, clipboard, input helpers and stubs

> Status: done (2026-12-26) · Depends on: S16 (v1.5.0) · Deliverable: the remaining 46
> raylib 6.5-dev functions in the **Window / input / desktop** ledger area — real
> touch/mouse emulation, gestures, clipboard and input helpers; documented compatibility
> stubs for window/cursor APIs — host tests + hardware evidence, ledger regenerated
> (515/630 implemented, 115 absent; Window/input/desktop 103/103), v1.6.0 release

## Goal

Close the **Window / input / desktop** ledger area (57/103 → 103/103) with an explicit
split between functions with real behaviour on PS Vita and documented compatibility
stubs. The 46 absent functions are:

- **Input helpers (5):** `IsKeyPressedRepeat`, `GetCharPressed`, `GetKeyName`,
  `SetGamepadMappings`, `SetGamepadVibration`.
- **Virtual mouse and cursor (20):** `GetMouseX`, `GetMouseY`, `GetMousePosition`,
  `GetMouseDelta`, `GetMouseWheelMove`, `GetMouseWheelMoveV`, `IsMouseButtonPressed`,
  `IsMouseButtonDown`, `IsMouseButtonReleased`, `IsMouseButtonUp`, `SetMousePosition`,
  `SetMouseOffset`, `SetMouseScale`, `SetMouseCursor`, `ShowCursor`, `HideCursor`,
  `IsCursorHidden`, `EnableCursor`, `DisableCursor`, `IsCursorOnScreen`.
- **Clipboard (4):** `SetClipboardText`, `GetClipboardText`, `SetClipboardImage`,
  `GetClipboardImage`.
- **Touch gestures (8):** `SetGesturesEnabled`, `IsGestureDetected`,
  `GetGestureDetected`, `GetGestureHoldDuration`, `GetGestureDragVector`,
  `GetGestureDragAngle`, `GetGesturePinchVector`, `GetGesturePinchAngle`.
- **Window/event stubs (9):** `SetWindowSize`, `SetWindowPosition`, `SetWindowMinSize`,
  `SetWindowMaxSize`, `SetWindowMonitor`, `SetWindowOpacity`, `SetWindowFocused`,
  `EnableEventWaiting`, `DisableEventWaiting`.

Also add the missing public types/enums `MouseButton` (+ `MOUSE_LEFT_BUTTON`/
`MOUSE_RIGHT_BUTTON`/`MOUSE_MIDDLE_BUTTON` macros), `MouseCursor` and `Gesture`.
Signatures come from `third_party/raylib_ref/raylib-6.5-dev.h`; gesture thresholds and
mouse/clipboard semantics follow raylib 6.5-dev `rcore.c`/`rgestures.h`, adapted to the
Vita pad/touch snapshot and fixed 960×544 display.

## Scope / non-goals

- In scope: the 46 functions (real or documented stubs), three new public enums/macros,
  virtual mouse from front touch, raylib-compatible touch gesture state machine, key
  repeat/char queue/key names, in-process text/image clipboard, best-effort vibration
  pass-through to paired controllers (`sceCtrlSetActuator`), window/cursor compatibility
  stubs, host tests, a hardware verification example, ledger/docs updates, v1.6.0 release,
  lessons/recipes/skill.
- Non-goals: system-wide Vita clipboard (no public VitaSDK clipboard API; in-process only),
  on-screen keyboard/IME (`sceIme` is available in the SDK but a full text-entry UI is out
  of scope; `GetCharPressed` maps the existing key events), physical mouse/wheel hardware
  (no wheel events; wheel reports 0), right-stick mouse pointer (pin: touch-driven only),
  real window resizing/moving/opacity on the fixed Vita display, haptic support on the
  internal PCH-1000 pad (no actuator; paired controllers only), 3D/shaders/VR (106) and
  PSP `PSP_*` platform functions (9).

## Baseline and verified survey (2026-12-26)

- Ledger at v1.5.0: 469/630 implemented, 161 absent; Window/input/desktop 57/103 with the
  46 functions above absent; absent tracked types 26 include `Gesture`, `MouseButton`,
  `MouseCursor` (after S17: 23).
- `include/raylib.h` already has all `KEY_*`/`KEY_SPACE`/`KEY_ESCAPE`/arrows/etc. enum
  values used by the pad mapping, `Touch` APIs (`GetTouchPosition`, `GetTouchPointId`,
  `GetTouchPointCount`), gamepad queries, `GetKeyPressed` key queue, and pointer
  signatures for `Image`/`IsImageValid`/`ImageCopy`/`GetPixelDataSize`/`UnloadImage`
  (usable for clipboard image deep copies).
- Core input (`src/core/v2d_input.c` / `v2d_input.h`): portable snapshot updated by
  `v2d__input_update(const V2dInputRaw *raw)` (called from `v2d_vita_input.c` with
  `raw.timestamp_us = sceKernelGetProcessTimeWide()`); pad map (CROSS=KEY_SPACE,
  CIRCLE=KEY_BACKSPACE, SQUARE=KEY_Z, TRIANGLE=KEY_X, D-pad=arrows, L/R=KEY_Q/E,
  SELECT/START=KEY_TAB/KEY_ESCAPE, PS TV L2/R2/L3/R3=shift/ctrl), key-down/pressed
  bitmasks, key queue (`GetKeyPressed`), touch arrays (`touch_count`, ids, positions
  front-first then rear id+16, capped at 8), host raw injection used by `test_input`.
- Platform input (`src/platform/vita/v2d_vita_input.c`): Ext2 buttons + Positive2/Positive
  axes (LL-049), front/rear touch raw; `sceCtrlSetActuator(port, SceCtrlActuator*)` exists
  in VitaSDK (`small`/`large` 0..255, comment: port 1+ = paired controllers; internal
  Vita pad has no actuator). `SceCtrl_stub` is already linked by examples.
- Window layer (`src/platform/vita/v2d_vita_window.c`): fixed `V2D_SCREEN_WIDTH×HEIGHT`
  960×544, `window_noop_log(name)` helper (one INFO line per call site), existing stubs
  (`SetWindowTitle`, `SetWindowIcon(s)`, `Minimize/Maximize/Restore/ToggleFullscreen`),
  `GetWindowPosition` `{0,0}`, `GetWindowScaleDPI` `{1,1}`, `IsWindowFocused` = not
  `FLAG_WINDOW_UNFOCUSED`, `GetScreenWidth/Height` fixed 960×544.
- Reference semantics read from `/tmp/nikmes-check/raylib/src/rcore.c`,
  `rgestures.h` and `platforms/rcore_psp.c`:
  - `IsKeyPressedRepeat` reads per-frame OS key-repeat flags; `GetCharPressed` pops a
    unicode queue, returns 0 when empty; `GetKeyName` returns QWERTY key name (PSP stub
    returns `""`); `SetGamepadMappings` PSP returns 0/DEBUG; `SetGamepadVibration` PSP
    no-op DEBUG; VitaSDK does have `sceCtrlSetActuator` for paired controllers.
  - Mouse: touches are treated as mouse buttons by touch index (`currentTouchState[button]`);
    `GetMousePosition = (currentPosition + offset) * scale`; `GetMouseDelta =
    (current - previous) * scale`; `GetMouseWheelMove` = larger of wheel X/Y;
    `DisableCursor` hides+locks, `EnableCursor` unlocks+shows, `IsCursorOnScreen` is a
    state flag; `SetMousePosition` resets current/previous; `SetMouseCursor` stores cursor.
  - Gestures (`rgestures.h`): default `enabledFlags = 0x3FF` (all); thresholds
    `MIN_TAP_TIME 0.3`, `MIN_HOLD_TIME 0.6`, `MAX_DOUBLETAP_RANGE 0.03`,
    `MIN_DRAG_TIME 0.3`, `MIN_DRAG_MOVEMENT 0.005`, `MIN_DRAG_DISTANCE 0.015`,
    `MIN_SWIPE_FORCE 0.2`, `MIN_PINCH_DISTANCE 0.005`; normalized [0..1] screen coords;
    `IsGestureDetected` uses `(enabledFlags & current) == gesture` (equality quirk);
    `GetGestureDetected` returns `enabledFlags & current`; gestures are detected from the
    primary touch points with a per-frame update; TAP/DOUBLETAP/SWIPE reset next frame;
    DRAG/HOLD/PINCH persist until touch up.
  - Clipboard: desktop is platform-specific (GLFW/SDL); PSP stub logs warning/returns
    empty/NULL. VitaSDK has no public clipboard header; implement an in-process clipboard.
  - Window setters are platform-specific; PSP/Vita have a fixed screen so setters are
    no-ops/state only.
- Host tests currently 28/28 (`test_input` covers snapshot/mapping/touch); hardware loop
  PCH-1000 fw 3.70 at 192.168.0.109, `VITD00001`, FPS overlay `(5..88,5..24)` avoided.

## Pinned decisions (2026-12-26, D-060)

### S17-T0 — Header types + input helpers (5 functions)

- Add to `include/raylib.h` with raylib 6.5-dev values:
  `typedef enum { MOUSE_BUTTON_LEFT = 0, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE,
  MOUSE_BUTTON_SIDE, MOUSE_BUTTON_EXTRA, MOUSE_BUTTON_FORWARD, MOUSE_BUTTON_BACK }
  MouseButton;` + `#define MOUSE_LEFT_BUTTON MOUSE_BUTTON_LEFT` (and RIGHT/MIDDLE);
  `MouseCursor` (DEFAULT..NOT_ALLOWED 0..10); `Gesture` (NONE=0, TAP=1, DOUBLETAP=2,
  HOLD=4, DRAG=8, SWIPE_RIGHT=16, SWIPE_LEFT=32, SWIPE_UP=64, SWIPE_DOWN=128, PINCH_IN=256,
  PINCH_OUT=512); declarations for all 46 functions. Expected ledger: **515/630
  implemented, 115 absent, Window/input/desktop 103/103**, header raylib.h 539 functions,
  documented public functions 562, raylib 6.2 absent 106 (3D only), absent types 26 → 23.
- `IsKeyPressedRepeat(int key)`: deterministic core key-repeat state on the existing
  per-port key bitmasks: initial press queues no repeat; while held, repeat fires after
  0.5 s then every 0.1 s (frame-time measured from `raw.timestamp_us`, host tests inject
  timestamps); `IsKeyPressedRepeat` returns true only on the frame a repeat fires for a
  valid key; release resets; repeat flags cleared every input update so it is frame-edge
  like `IsKeyPressed`. Works for mapped keys (D-pad arrows repeat for menus).
- `GetCharPressed(void)`: core char queue (16 entries) filled on key-press events (same
  source as `GetKeyPressed`, no repeats) with a mapping table: `KEY_SPACE` → `' '`,
  `KEY_A..KEY_Z` → lowercase `'a'..'z'` (covers pad-mapped Z/X/Q/E and future keys),
  `KEY_ZERO..KEY_NINE` → digits; controls/arrows/escape/tab/backspace map to nothing;
  pops one char per call and returns 0 when empty. No on-screen keyboard (document that
  full text entry needs a custom UI or future `sceIme` integration).
- `GetKeyName(int key)`: static lookup table of lowercase names for raylib `KEY_*`
  values (letters `"a".."z"`, digits `"0".."9"`, `"space"`, `"escape"`, `"tab"`,
  `"backspace"`, `"up"`, `"down"`, `"left"`, `"right"`, `"left shift"`, `"right shift"`,
  `"left control"`, `"right control"`, `"enter"`, punctuation names); `KEY_NULL`/unknown →
  `""`; no logging (called per frame).
- `SetGamepadMappings(const char *mappings)`: fixed Vita pad mapping; ignore mappings with
  one LOG_DEBUG and return 0 (matches raylib PSP 6.5-dev); no allocation.
- `SetGamepadVibration(int gamepad, float leftMotor, float rightMotor, float duration)`:
  clamp motors 0..1, invalid gamepad (<0 or >=4) ignored; gamepad 0 (internal Vita pad,
  no actuator) is a no-op (LOG_DEBUG once); gamepad 1..3 call weak platform hook
  `v2d__platform_set_vibration(port, small, large)` implemented in
  `v2d_vita_input.c` via `sceCtrlSetActuator(port, &SceCtrlActuator{ small = right*255,
  large = left*255 })` (port = gamepad index 1..3 for paired controllers; mapping
  documented as best effort). Duration > 0 schedules an expiry checked in
  `v2d__input_update` (calls hook with 0,0 once elapsed), duration <= 0 stops immediately;
  no timer thread/allocation. Host tests define a strong hook stub to capture
  calls/expiry; PCH-1000 has no rumble so audibility/vibration on PS TV + DualShock is a
  manual hardware checklist item.

### S17-T1 — Virtual mouse and cursor state (20 functions)

- **Virtual mouse source:** front-panel touch points from the input snapshot.
  - Position: `currentPosition` follows front touch point 0's screen coordinates
    (960×544, float); when no front touch is active it retains the last position (initial
    `{0,0}`; `SetMousePosition(x,y)` sets it). Rear touch is excluded.
  - Buttons: map active front touch point index 0 → `MOUSE_BUTTON_LEFT`, index 1 →
    `MOUSE_BUTTON_RIGHT`, index 2 → `MOUSE_BUTTON_MIDDLE` (raylib maps touch indices to
    mouse buttons in `IsMouseButton*`); side/extra/forward/back are always inactive.
    `IsMouseButtonPressed`/`Released` are frame edges from the previous snapshot;
    `IsMouseButtonDown` = active; `IsMouseButtonUp` = !down; invalid button indices return
    false (Up returns true? pin: invalid index → false for all four, matching bounds).
  - Wheel: `GetMouseWheelMove` = 0.0f, `GetMouseWheelMoveV` = `{0,0}` (no wheel hardware).
  - `GetMousePosition` = `(current + offset) * scale`; `GetMouseX/Y` = integer casts of
    that; `GetMouseDelta` = `(current - previous) * scale`; `SetMousePosition(x,y)` sets
    current and previous to `(x,y)` (delta 0); `SetMouseOffset(x,y)` / `SetMouseScale(sx,sy)`
    set the offset/scale factors (clamp scale? pin: store as given, 0 allowed — raylib does
    not clamp; document).
  - Cursor state: `cursorHidden` default false, `cursorLocked` default false; `ShowCursor`
    → hidden false; `HideCursor` → hidden true; `IsCursorHidden` returns hidden;
    `DisableCursor` → hidden true + locked true; `EnableCursor` → hidden false + locked
    false; `IsCursorOnScreen` returns true when reported mouse position is inside
    `0 <= x < 960, 0 <= y < 544`; `SetMouseCursor(int)` clamps/stores the cursor enum
    (MOUSE_CURSOR_*), no visual cursor is drawn (documented; state only).
  - Scroll/position only updates once per `v2d__input_update`; previous positions/buttons
    copied each frame; host tests drive `v2d__input_update` raw snapshots with front touch
    points to verify position/delta/edges/scale/offset/cursor state; hardware example
    checks initial/state APIs and live touch→mouse HUD (manual touch checklist).

### S17-T2 — Clipboard (4 functions)

- New core `v2d_clipboard.c` in-process clipboard (main-thread only; no system clipboard
  in VitaSDK):
  - `SetClipboardText(const char *text)`: NULL or empty clears; copies up to 64 KiB
    (`V2D_CLIPBOARD_TEXT_MAX`), longer text truncates with one warning; replaces previous
    text (MemAlloc/MemFree). `GetClipboardText()` returns pointer to the stored string,
    `""` when unset/cleared (never NULL; valid until next set/clear).
  - `SetClipboardImage(Image image)`: validate `IsImageValid` (data, width/height > 0,
    known format); reject images whose pixel data exceeds 16 MiB
    (`V2D_CLIPBOARD_IMAGE_MAX`) or null data with a warning and false; deep-copy with
    `ImageCopy` into the clipboard (free previous), return true. `GetClipboardImage()`
    returns a deep copy (`ImageCopy`) of the stored image or a zeroed `Image` when empty;
    caller frees with `UnloadImage`. Images freed on shutdown? pin: clipboard buffers are
    static process lifetime (no library shutdown hook needed, but free/replace on set).
  - Host tests cover text set/get/clear/cap, image set/get copy independence, empty image,
    oversized/invalid image rejection, caller-unloaded returned image.

### S17-T3 — Touch gestures (8 functions)

- New core `v2d_gestures.c` implementing raylib's `rgestures.h` state machine over the
  input snapshot's **front** touch points (0–2 active; rear excluded):
  - `SetGesturesEnabled(unsigned int flags)` stores `enabledFlags` (default `0x3FF` =
    all TAP..PINCH_OUT, matching raylib); `IsGestureDetected(g)` returns
    `(enabledFlags & current) == g` (raylib equality quirk); `GetGestureDetected()`
    returns `enabledFlags & current`; getters: hold duration only while current==HOLD,
    drag vector/angle computed every frame while touch down, pinch vector/angle while two
    touch points are down.
  - Update once per frame from `v2d__input_update` with time = `raw.timestamp_us / 1e6`
    (monotonic platform process time; host tests inject timestamps). Normalize positions
    to `x/960, y/544`. Copy raylib thresholds/state transitions verbatim: TAP on short
    release, DOUBLETAP within 0.3 s and 0.03 range, HOLD after >0.6 s, DRAG after >0.3 s
    with distance >=0.005, SWIPE on release distance >=0.015 with intensity >0.2 and
    angle quadrants (right <30|>330, up 30..150, left 150..210, down 210..330), PINCH
    IN/OUT when two points move ≥0.005; TAP/DOUBLETAP/SWIPE clear on the next frame;
    DRAG/HOLD/PINCH persist until touch up; touch down resets drag/hold/tap counter rules
    from the reference.
  - Host tests drive synthetic touch raw frames/timestamps: tap, double tap, hold duration
    growth, drag vector/angle, four swipe directions, pinch in/out, enabled-flag gating and
    default all-enabled, next-frame reset semantics; hardware example displays live
    gesture/mouse HUD and lists manual touch checklist (automated checks cover defaults
    and getters with no touch).

### S17-T4 — Window/event compatibility stubs (9 functions)

- In `src/platform/vita/v2d_vita_window.c` (fixed 960×544 display):
  - `SetWindowSize(width,height)`: no-op with `window_noop_log("SetWindowSize")`
    (screen remains 960×544; state not changed); `SetWindowMinSize`/`SetWindowMaxSize`:
    store requested values in window state (optional, no getter) or log once
    (`window_noop_log`); no resize capability.
  - `SetWindowPosition(x,y)`: no-op logged once (`GetWindowPosition` stays `{0,0}`);
    `SetWindowMonitor(monitor)`: no-op logged once; `SetWindowOpacity(opacity)`: no-op
    logged once (clamp not applied to anything); `SetWindowFocused()`: clear
    `FLAG_WINDOW_UNFOCUSED` (matches `IsWindowFocused` semantics), no log.
  - `EnableEventWaiting`/`DisableEventWaiting`: no-op logged once (EndDrawing always polls
    and waits vblank; event-wait control unsupported).
  - All nine callable before/after init without changing screen/render dimensions;
    documented as fixed-display compatibility stubs. Hardware example checks
    `GetScreenWidth/Height` remain 960×544 and callables; host not applicable (platform
    window layer).

### S17-T5–T7 — Tests, hardware verification, release

- Host tests: new `tests/test_input_extras.c` (or split gesture/clipboard) covering key
  repeat timing (0.5 s / 0.1 s with injected timestamps), `GetCharPressed` queue mapping,
  `GetKeyName`, `SetGamepadMappings` return 0, vibration hook capture/clamp/expiry, virtual
  mouse position/edges/scale/offset/SetMousePosition/cursor states, clipboard text/image
  roundtrip/limits/copy independence, gestures (all types, flags, normalized thresholds,
  next-frame reset); extend `tests/test_input.c` if raw snapshot hooks are needed. Existing
  28 tests stay green (host test count **29**).
- Hardware example `examples/raylib_input_gaps` (`VITD00001`, PCH-1000 fw 3.70): calls
  all 46 functions with PASS/FAIL log lines — key name/repeat/char/gamepad mapping/vibration
  callable, cursor state show/hide/enable/disable/IsCursorHidden/IsCursorOnScreen,
  SetMousePosition/offset/scale + GetMouse* states, wheel zero, clipboard text/image
  roundtrip and copy independence, gesture set/get defaults and getters with no touch,
  all 9 window/event stubs keeping 960×544, screenshot `input_gaps.png`, live HUD showing
  mouse position/buttons/gesture/touch count; manual checklist for front-touch mouse
  emulation, tap/drag/hold/swipe/pinch and PS TV paired vibration (internal pad has no
  rumble).
- Ledger/docs: regenerate ledger (515 implemented / 115 absent; Window/input/desktop
  103/103; 0 mismatches; types absent 26→23), update `docs/api.md` (remove window absent
  list; add rows/conventions; documented 562, absent 106 against 6.2 / 115 against
  6.5-dev), design D-060 results → D-061, release notes v1.6.0, plan/README/index/sprints
  README, lessons LL-089+, recipe `raylib-window-input-desktop-gaps.md`, skill refs +
  `install_skill.sh`, `check_release.sh` green (29 tests, 46 VPKs), annotated tag `v1.6`.

## Implementation readiness review (2026-12-26)

Checked against tree `08cacd4` (v1.5.0 + S17 plan):
- **Header/protocol:** all 46 signatures copied from
  `third_party/raylib_ref/raylib-6.5-dev.h`; adding declarations plus `MouseButton`/
  `MouseCursor`/`Gesture` enums and `MOUSE_*` macros made the ledger report 515/630
  implemented / 115 absent / 0 type mismatches with no bodies yet (Window/input/desktop
  57/103 → 103/103 declared, absent types 26 → 23).
- **Input core:** `v2d__input_update` already receives `raw.timestamp_us` (platform
  process-time microseconds) and host tests inject raw pad/touch snapshots through the
  same function, so key-repeat timers, gesture time and vibration expiry can all be
  host-tested deterministically; previous key state is snapshotted at frame begin
  (`frame_open`), and mouse previous state was added at the same point to preserve
  pressed/released edges across re-polls. Touch arrays are front-first with rear ids
  +16, so front touch count/indices 0–2 are available for virtual mouse/gestures.
- **Platform hooks:** VitaSDK `sceCtrlSetActuator` exists in `SceCtrl_stub` and takes
  `SceCtrlActuator {small, large}` for paired controllers (port 1+); the weak
  `v2d__platform_set_vibration` hook keeps host tests independent. `v2d_vita_window.c`
  already has `window_noop_log` and `s_window_flags`, so the 9 window/event stubs fit the
  existing one-time-log policy; `SetWindowFocused` can clear `FLAG_WINDOW_UNFOCUSED`.
- **Clipboard/gestures:** `ImageCopy`/`IsImageValid`/`GetPixelDataSize`/`UnloadImage`
  exist in core (host clipboard tests need `TraceLog`/`UnloadFileData` stubs when the
  platform layer is absent); raylib `rgestures.h` state machine thresholds and semantics
  were read from the reference; keeping the last touch position on touch-up is required
  for correct tap/swipe classification (LL-090).
- **Hardware loop:** console reachable (PCH-1000 fw 3.70, 192.168.0.109), `VITD00001`;
  example requires no bundled assets and avoids the top-left FPS overlay; PS TV paired
  controller vibration and real touch interaction remain manual checklist items (no
  remote touch injection).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S17-T0 | Header types (`MouseButton`, `MouseCursor`, `Gesture` + macros) + 46 declarations; input helpers (`IsKeyPressedRepeat`, `GetCharPressed`, `GetKeyName`, `SetGamepadMappings`, `SetGamepadVibration`) | repeat/char/key-name/mappings/vibration host tests + hardware checks; paired-controller actuator hook callable | done — enums/macros + 46 declarations; `v2d_input.c`: deterministic key repeat (0.5 s/0.1 s from `raw.timestamp_us`, frame-edge), 16-entry char queue (space/lowercase A–Z/digits), lowercase `GetKeyName` table, `SetGamepadMappings` ignores/returns 0, `SetGamepadVibration` clamps/internal pad no-op/paired hook + expiry; `v2d_vita_input.c` `v2d__platform_set_vibration` → `sceCtrlSetActuator`; host `test_input_extras` + hardware `key_name`, `key_repeat_idle`, `char_empty`, `gamepad_mappings`, `vibration_callable` PASS |
| S17-T1 | Virtual mouse + cursor state (20 functions) | touch→mouse position/buttons/edges/delta/scale/offset/wheel-0 host tests; cursor state semantics; hardware callable/state checks | done — front touch index 0/1/2 → L/R/M buttons, touch 0 position 960×544 retained on release, `SetMousePosition` resets current+previous, `(current+offset)*scale` position, scaled delta, wheel 0, invalid indices false, cursor hidden/locked state, `IsCursorOnScreen` inside 960×544, `SetMouseCursor` enum state (no visual cursor); host mouse/cursor tests + hardware `mouse_*`, `cursor_*` PASS |
| S17-T2 | In-process clipboard: `Set/GetClipboardText`, `Set/GetClipboardImage` | text/image roundtrip, copy independence, caps/invalid rejection host tests; hardware roundtrip | done — `v2d_clipboard.c`: text 64 KiB cap/truncation, NULL/empty clears, getter never NULL; image RGBA8 validation + 16 MiB cap + `ImageCopy` deep copies both ways, caller frees; host clipboard block + hardware `clipboard_text`, `clipboard_clear`, `clipboard_image_invalid`, `clipboard_image_set`, `clipboard_image_get` PASS |
| S17-T3 | Touch gestures: `SetGesturesEnabled`, `IsGestureDetected`, `GetGestureDetected`, drag/pinch/hold getters | host gesture state-machine tests (tap/doubletap/hold/drag/swipe/pinch/flags/reset); hardware defaults/getters + HUD | done — `v2d_gestures.c` raylib `rgestures` state machine over first two front touches (normalized, time from raw timestamp, retained touch-up position, default flags 0x3FF, equality `IsGestureDetected`, exact thresholds); host gesture tests (tap/double tap/hold duration/drag/swipe right+up/pinch in+out/flags/reset) + hardware `gesture_default_none`, `gesture_getters`, `gesture_enable_flags` PASS |
| S17-T4 | Window/event compatibility stubs (9 functions) | callable, screen stays 960×544, one-time logs; hardware checks | done — `v2d_vita_window.c`: `SetWindowSize/Position/MinSize/MaxSize/Monitor/Opacity`, `Enable/DisableEventWaiting` no-ops via `window_noop_log`; `SetWindowFocused` clears `FLAG_WINDOW_UNFOCUSED`; hardware `window_fixed_screen` PASS + single `WINDOW: SetWindowSize is a no-op on the fixed 960x544 PS Vita screen` log |
| S17-T5 | Host tests + docs/ledger update (api.md, design notes, ledger `--check` 515/115, Window 103/103, documented 562, types 23) | `ctest --preset host` green (29 tests); ledger check green; `check_no_gl` green | done — host 29/29 (new `test_input_extras`); API docs 562; ledger 515/630 (115 absent; Window/input/desktop 103/103, 0 mismatches; types 23); `check_no_gl.sh` green |
| S17-T6 | Hardware verification example `examples/raylib_input_gaps` on PCH-1000 fw 3.70: all 46 functions, clipboard, HUD, manual touch/vibration checklist | PASS log lines, `input_gaps.png` 960×544, clean `shutdown: complete` | done — `examples/raylib_input_gaps` (`VITD00001`, PCH-1000 fw 3.70): **27/27 PASS** covering all 46 functions, 960×544 `input_gaps.png`, single window no-op log, clean `shutdown: complete`; manual touch HUD/PS TV vibration logged checklist (not remotely injected; internal pad has no actuator) |
| S17-T7 | Release v1.6.0: version bump, release notes, D-060 results (D-061), LL/recipe/skill, `check_release.sh`, tag `v1.6` | `check_release.sh` green; tag on verified tree; skill diff empty; docs current | done — v1.6.0, `docs/release-notes-v1.6.md`, D-061 results, LL-089..LL-093, recipe `raylib-window-input-desktop-gaps.md`, skill refs updated+installed (diff empty), `check_release.sh` green, annotated tag `v1.6` |

## Implementation order

1. **S17-T0** header types + input helpers (key repeat/char/key name/mappings/vibration
   hook; host tests).
2. **S17-T1** virtual mouse + cursor state on the existing input snapshot (host tests).
3. **S17-T2** clipboard core (host tests).
4. **S17-T3** gesture state machine (host tests with synthetic raw touch/timestamps).
5. **S17-T4** window/event stubs; **S17-T5** host tests/docs/ledger; **S17-T6** hardware
   example; **S17-T7** v1.6.0 release.

## Exit criteria

- [x] All 46 Window/input/desktop functions declared with exact raylib 6.5-dev signatures
      and implemented (real or documented stub); `MouseButton`, `MouseCursor`, `Gesture`
      enums added; Window/input/desktop ledger 103/103, total 515/630, 115 absent, 0
      mismatches; absent types 23.
- [x] Host tests green (29/29) including key repeat/char/key names/vibration hook, virtual
      mouse/cursor, clipboard text/image, gesture state machine; existing tests unchanged.
- [x] Hardware verification example passes on PCH-1000 fw 3.70: all 46 function checks
      PASS, clipboard roundtrip, window stubs keep 960×544, screenshot 960×544, clean
      `shutdown: complete`; manual touch/gesture/vibration checklist recorded (internal
      pad has no rumble; paired PS TV controller vibration unverified without hardware).
- [x] v1.6.0 release: release notes, api.md, design D-060/D-061, plan/README/index, LL,
      recipe, skill updated + installed (diff empty), annotated tag `v1.6`.

## Lessons and recipes

- LL entries for virtual mouse from touch (raylib touch→button index mapping, offset/scale
  math, delta reset), gesture state machine threshold timing/timestamp source, key repeat
  and char queue mapping on a pad-only device, clipboard allocation/ownership caps,
  `sceCtrlSetActuator` paired-controller scope + duration expiry, fixed-display window
  stub policy.
- Recipe `raylib-window-input-desktop-gaps.md` (input helpers, virtual mouse/cursor,
  clipboard, gestures, window stubs); update `docs/recipes/README.md`.
- Skill: update `docs/skill/psvitadeveloper/references/{audio-and-input,
  raylib-compat-and-testing}.md`; re-run `scripts/install_skill.sh`, verify diff empty.

## Notes

- Created from the v1.5.0 ledger (Window/input/desktop 57/103, 46 absent) and a survey of
  `src/core/v2d_input.c`, `src/platform/vita/v2d_vita_input.c`,
  `src/platform/vita/v2d_vita_window.c`, raylib 6.5-dev `rcore.c`/`rgestures.h`/
  `platforms/rcore_psp.c`, and VitaSDK `ctrl.h`; no implementation started.
- After S17, the only absent areas are 3D/shaders/VR/automation (106) and PSP platform
  (9) — both outside the native 2D PS Vita library scope.
- Implementation notes/deviations: touch-up gesture frames keep the previous touch
  position (zeroing it misclassified taps as swipes; fixed before hardware);
  `IsGestureDetected(GESTURE_NONE)` retains raylib's equality quirk; rear touch is
  excluded from virtual mouse and gestures; paired-controller vibration is callable but
  unverified without a PS TV pad; the example's 120-frame close average (30.85 fps,
  3.89 s) includes one blocking `TakeScreenshot` (LL-074).
