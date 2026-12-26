# Raylib window, input and desktop gaps on PS Vita

**When** — you need the raylib 6.5-dev window/input/desktop surface on a handheld with a
pad, front/rear touch, a single fixed 960×544 display and no OS cursor/clipboard:
input helpers, virtual mouse/cursor, in-process clipboard, touch gestures and
fixed-display window stubs. Companion to [vita-pad-and-touch-mapping.md](vita-pad-and-touch-mapping.md).

**Prerequisites** — core input snapshot (`v2d_input.c`), raw touch injection for host
tests, VitaSDK `SceCtrlActuator`/`sceCtrlSetActuator` (paired controllers), `ImageCopy`/
`IsImageValid`/`GetPixelDataSize`/`UnloadImage`, `window_noop_log` in the Vita window layer.

## Steps

1. **Header/types**: add `MouseButton` (0..6 + `MOUSE_LEFT/RIGHT/MIDDLE_BUTTON` macros),
   `MouseCursor` (0..10), `Gesture` (NONE..PINCH_OUT bit flags) and all 46 declarations.
2. **Input helpers (`v2d_input.c`)**
   - Key repeat: per-key `next_us` array; initial press schedules `ts + 500 ms`; while held
     and `ts >= next_us`, set a frame-edge repeat flag and `next_us = ts + 100 ms`; release
     clears; clear flags each input update.
   - Char queue: 16 entries filled on key-press events (space → `' '`, A–Z → lowercase,
     digits); pop one per `GetCharPressed`, return 0 empty.
   - `GetKeyName`: static lowercase switch for `KeyboardKey` values; unknown/`KEY_NULL` →
     `""`; no logging.
   - `SetGamepadMappings`: ignore with one DEBUG, return 0.
   - `SetGamepadVibration`: clamp motors; gamepad 0 no-op (internal pad has no actuator);
     gamepad 1..3 call weak `v2d__platform_set_vibration(port, small, large)`; store expiry
     checked in `v2d__input_update` (send 0,0 when elapsed); duration <= 0 stops now.
     Platform hook in `v2d_vita_input.c` calls `sceCtrlSetActuator(port, {small, large})`
     with `small = right*255`, `large = left*255`.
3. **Virtual mouse + cursor (`v2d_input.c`)**
   - Front touch index 0/1/2 → left/right/middle buttons; touch 0 drives position in
     960×544; retain last position when released; rear touch excluded.
   - Snapshot previous position/buttons at frame begin; `GetMousePosition =
     (current + offset) * scale`; `GetMouseDelta = (current - previous) * scale`; wheel 0;
     `SetMousePosition` resets both; invalid button indices return false.
   - Cursor state hidden/locked (`Show/Hide`, `Enable/DisableCursor`, `IsCursorHidden`),
     `IsCursorOnScreen` tests reported position in `0..959 × 0..543`, `SetMouseCursor`
     stores clamped enum; no visual cursor.
4. **Clipboard (`v2d_clipboard.c`)**
   - Text: `MemAlloc` copy, 64 KiB cap with warning, NULL/empty clears, getter returns
     `""` when unset.
   - Image: validate `IsImageValid`; reject pixel data > 16 MiB via `GetPixelDataSize`;
     store `ImageCopy`; getter returns `ImageCopy` (zero image when empty); caller frees.
5. **Gestures (`v2d_gestures.c`)**
   - Port raylib `rgestures.h` state machine: normalized front touch 0..1, default
     enabled flags `0x3FF`, thresholds (tap 0.3, double-tap 0.03 range/0.3 s, hold 0.6,
     drag 0.3/0.005/0.015, swipe 0.2 force, pinch 0.005), equality
     `IsGestureDetected`, `GetGestureDetected = enabled & current`.
   - Keep last touch positions when `pointCount == 0` so touch-up uses the real up
     position; run update from `v2d__input_update` with `raw.timestamp_us / 1e6`.
6. **Window stubs (`v2d_vita_window.c`)**
   - `SetWindowSize/Position/MinSize/MaxSize/Monitor/Opacity`,
     `Enable/DisableEventWaiting` → `window_noop_log` no-ops; `SetWindowFocused` clears
     `FLAG_WINDOW_UNFOCUSED`; screen stays 960×544.

## Verify

- Host: `ctest --preset host` (29/29) — `test_input_extras` covers enums, key repeat
  timing/char queue/key names/mappings, vibration hook capture/clamp/expiry, virtual mouse
  position/buttons/edges/delta/offset/scale/cursor, clipboard text/image copy/caps, gestures
  tap/double-tap/hold/drag/swipe/pinch/flags/reset.
- Hardware `examples/raylib_input_gaps` (`VITD00001`, PCH-1000 fw 3.70): **27/27 PASS**
  covering all 46 functions, single `WINDOW: SetWindowSize is a no-op…` log, 960×544
  `input_gaps.png`, clean `shutdown: complete`; manual checklist: touch/drag/pinch live HUD
  and PS TV paired vibration.

## Pitfalls

- Zeroing gesture positions on the touch-up frame turns every tap into a swipe (LL-090).
- Keep previous mouse state at frame begin, not per poll, or a second poll in the same
  frame loses pressed/released edges (LL-089).
- Key and char queues are rebuilt per poll; consume them before calling `PollInputEvents`
  again.
- `IsGestureDetected` uses raylib's equality check, so `GESTURE_NONE` is true whenever
  the masked current gesture is 0 (LL-090).
- Internal PCH-1000 pad has no actuator; `sceCtrlSetActuator` only affects paired
  controllers (ports 1..3) and returns an error otherwise (LL-093).
- Clipboard is in-process only; callers own returned images and must `UnloadImage` them
  (LL-092).
