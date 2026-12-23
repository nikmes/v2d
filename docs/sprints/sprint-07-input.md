# Sprint 07 — Input

> Status: planned · Depends on: S01 · Deliverable: input snapshot with pad, sticks,
> touch and raylib-compatible queries

## Goal

Poll the Vita controls once per frame into an immutable snapshot and expose raylib's
keyboard/gamepad/touch queries with library-computed press/release edges.

## Scope / non-goals

In scope: snapshot polling (`sceCtrlPeekBufferPositiveExt2`, fallback), buttons, both
sticks with deadzone, front touch (rear touch opt-in), PSTV L2/R2/L3/R3, keys and
gamepad enums, edge detection, exit key, `PollInputEvents` hook. Not in scope: motion
sensors, gestures, remapping UI.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S07-T1 | Input snapshot: `V2dInputState` (down/pressed/released masks, axes, touch points, timestamp); poll once in `BeginDrawing`/`PollInputEvents`; `sceCtrlSetSamplingMode(ANALOG_WIDE)`, `sceCtrlPeekBufferPositiveExt2` with fallback | host test: edge sets computed from paired snapshots; no per-query platform calls | planned |
| S07-T2 | Button and key mapping: table from Vita buttons to raylib `GAMEPAD_BUTTON_*` (face, d-pad, L/R, middle) and `KEY_*` (documented table: CROSS=KEY_ENTER, CIRCLE=KEY_BACKSPACE, START=KEY_ESCAPE, SELECT=KEY_TAB, D-pad arrows, L/R=KEY_Q/KEY_E, SQUARE=KEY_Z, TRIANGLE=KEY_X, PSTV L2/R2/L3/R3); `IsKey*`, `IsGamepadButton*`, `GetKeyPressed`, `IsGamepadAvailable` | host test maps every physical bit both ways; hardware: each button logged by example | planned |
| S07-T3 | Analog axes and deadzone: `GetGamepadAxisMovement` for LEFT_X/Y, RIGHT_X/Y; configurable deadzone (default 0.2); clamping; PSTV Ext2 values | host tests: deadzone and sign conventions; hardware: sticks move a cursor | planned |
| S07-T4 | Touch: front `sceTouchPeek`, `GetTouchPosition`, `GetTouchPointCount`, `IsTouchDown`; rear touch only when enabled by a config flag/file; panel coordinate mapping to 960x544 | host tests mapping; hardware: touch points shown | planned |
| S07-T5 | Exit handling: `SetExitKey`, `WindowShouldClose` combining exit key, exit callback flag; `v2d_input()` extension pointer to snapshot | hardware: START or close callback exits cleanly | planned |
| S07-T6 | Example `core_input_gamepad`/`core_input_touch` and hardware evidence | example shows button and stick state; note recorded | planned |

## Exit criteria

- [ ] All mapping tables documented in `docs/api.md` (S10) or design.
- [ ] Edge detection and mapping host tests green.
- [ ] Pad, sticks, touch and PSTV extras verified on hardware (PSTV extras only if a
      PSTV/DS3/DS4 is available; otherwise marked unverified).

## Notes
