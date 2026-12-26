# v2d 1.6.0 release notes

Additive window/input/desktop release (Sprint 17) closing the last non-3D/non-Sony
ledger area with a clear split between real touch/input support and fixed-display
compatibility stubs. No breaking API changes.

## Highlights (46 new raylib 6.5-dev functions)

- **Input helpers (5):** `IsKeyPressedRepeat` (deterministic 0.5 s delay / 0.1 s interval
  repeat from input timestamps, frame-edge), `GetCharPressed` (16-entry queue: space,
  lowercase A–Z, digits; no controls/repeats), `GetKeyName` (lowercase key names,
  `""` for unknown/NULL), `SetGamepadMappings` (fixed Vita mapping: ignores, returns 0),
  `SetGamepadVibration` (internal pad no-op; paired controllers 1..3 use
  `sceCtrlSetActuator` via a platform hook, duration expiry checked in input update).
- **Virtual mouse + cursor (20):** front touch index 0/1/2 maps to left/right/middle
  buttons; touch 0 position in 960×544, retains last position, `SetMousePosition`
  resets current/previous; `(current + offset) * scale` position and scaled delta;
  mouse wheel reports 0 (no wheel); cursor visibility/lock state (`Show/HideCursor`,
  `Enable/DisableCursor`, `IsCursorHidden`), `IsCursorOnScreen` from reported position,
  `SetMouseCursor` stores the cursor enum (no visual cursor is drawn).
- **In-process clipboard (4):** `SetClipboardText`/`GetClipboardText` (64 KiB cap,
  `""` when unset, stable pointer until next set), `SetClipboardImage`/`GetClipboardImage`
  (valid RGBA8 images up to 16 MiB, deep copies both ways, caller frees with
  `UnloadImage`). VitaSDK exposes no system clipboard.
- **Touch gestures (8):** raylib `rgestures` state machine over the first two front touch
  points: `SetGesturesEnabled` (default all flags `0x3FF`), `IsGestureDetected`,
  `GetGestureDetected`, hold duration, drag vector/angle, pinch vector/angle. Thresholds
  match raylib 6.5-dev (tap/hold/drag/swipe/pinch); TAP/DOUBLETAP/SWIPE clear next frame,
  DRAG/HOLD/PINCH persist until touch up.
- **Fixed-display window/event stubs (9):** `SetWindowSize`, `SetWindowPosition`,
  `SetWindowMinSize`, `SetWindowMaxSize`, `SetWindowMonitor`, `SetWindowOpacity`,
  `EnableEventWaiting`, `DisableEventWaiting` are no-ops on the fixed 960×544 screen
  (one INFO log); `SetWindowFocused` clears `FLAG_WINDOW_UNFOCUSED`.
- Added `MouseButton` (+ `MOUSE_LEFT/RIGHT/MIDDLE_BUTTON` macros), `MouseCursor` and
  `Gesture` enums.

## Compatibility

- raylib 6.2: **539** `include/raylib.h` functions (513 shared with 6.2,
  `SetAudioPoolSize` and `SetClipboardImage` 6.5-dev only, 24 superset helpers);
  deliberately absent **106** (3D only, was 151); documented public functions **562**.
- Forward ledger vs raylib 6.5-dev: **515/630 (81.7%)**, 115 absent, 0 type mismatches
  (4 type-identical with parameter-name-only differences), 24 superset helpers, 23
  `v2d.h` extensions; tracked absent types 26 → 23.
- Coverage by area: 2D drawing/shapes/camera **89/89**, textures/images/color **125/125**,
  text/fonts **59/59**, audio **67/67**, core/files/system **72/72**, window/input/desktop
  **103/103** — all 100%. Remaining absent: 3D/shaders/VR/automation 106 and PSP platform 9.

## Validation

- Host tests: **29/29** (`ctest --preset host`), including new `test_input_extras`:
  enum values, key repeat timing/char queue/key names/mappings, vibration hook
  capture/clamp/expiry, virtual mouse position/buttons/edges/delta/offset/scale/cursor
  state, clipboard text cap/clear/copy independence and image deep-copy/limits, gesture
  state machine (tap, double tap, hold duration, drag, swipe right/up, pinch in/out,
  enabled flags, next-frame reset).
- Release gate: `scripts/check_release.sh` green — host tests (29), no-GL, API docs (562),
  compat ledger check (515/115), 46 VPKs, frame invariants.
- Hardware (PCH-1000 fw 3.70, clocks 333/222/0/111): new example
  `examples/raylib_input_gaps` (`VITD00001`) — **27/27 PASS** covering all 46 functions:
  enum values/key name/repeat/char/mappings/vibration callable, mouse position/delta/
  buttons/wheel/offset/scale/cursor states, clipboard text + image roundtrip and invalid
  rejection, gesture defaults/getters/flags, all 9 window stubs keeping 960×544 with a
  single `WINDOW: SetWindowSize is a no-op…` log; 960×544 screenshot `input_gaps.png`;
  clean `shutdown: complete`. Manual checklist: touch/drag/hold/swipe/pinch HUD and PS TV
  paired-controller vibration (internal PCH-1000 pad has no rumble).

## Known limitations

- No system clipboard (in-process only, main-thread); text truncated to 64 KiB, images
  capped at 16 MiB, `GetClipboardImage` returns a copy the caller must unload.
- `GetCharPressed` maps existing key events only; there is no on-screen keyboard/IME.
  Key repeat is deterministic from input timestamps rather than OS repeat settings.
- Virtual mouse uses front touch only (rear excluded); no wheel; side/extra/forward/back
  buttons never report down; no visual cursor is drawn and cursor lock only affects state.
- Gestures use the first two front touch points; `IsGestureDetected(GESTURE_NONE)` follows
  raylib's equality quirk `(enabled & current) == gesture`.
- `SetGamepadVibration` cannot vibrate the internal PCH-1000 pad (no actuator); paired
  controllers 1..3 map to `sceCtrlSetActuator` best-effort and expire by polling the input
  frame (not a timer thread). Vibration on PS TV + DualShock was not verified on hardware.
- Window position/size/min/max/monitor/opacity/event-waiting are no-ops on the fixed
  960×544 display; `SetWindowFocused` only clears the unfocused flag. Touch gesture/mouse
  interaction and vibration remain manual hardware checklist items; the example's close
  average fps includes one blocking `TakeScreenshot` readback.
