# Recipe: Vita pad, sticks and touch mapping (raylib 6.2 style)

**When** exposing PS Vita controls through raylib-compatible input queries, or porting
a game that expects `KEY_*`/`GAMEPAD_*` enums.

**Prerequisites** — VitaSDK `psp2/ctrl.h`, `psp2/touch.h`; a physical Vita for the
probe (input cannot be injected over VitaCompanion).

**Steps**

1. Put a diagnostic first (`examples/input_spike`): `sceCtrlSetSamplingMode(ANALOG_WIDE)`,
   `sceCtrlGetControllerPortInfo`, `sceCtrlPeekBufferPositiveExt2(0, &d, 1)`, and
   plain `sceCtrlPeekBufferPositive(0, &d, 1)` in parallel; log `buttons` hex and raw
   sticks/lt-rt on change; `sceTouchGetPanelInfo` for both ports and
   `sceTouchPeek` report id/force/x/y. Run it once and press every button/stick/touch.
2. Hardware facts measured on PCH-1000 fw 3.70 (LL-038): ports `1,0,0,0,0`;
   ANALOG_WIDE ret 0; Ext2 ret 1; sticks rest at 128; front panel active area =
   display `0..1919 × 0..1087`; rear active area `0..1919 × 108..889`; sampling ret 0.
3. Canonical bits: translate `SceCtrl` bits to portable `V2D_PAD_*` bits in the
   platform layer. Ext2 reports `L1/R1` (0x400/0x800) for Vita's L/R (per ctrl.h;
   confirm with the probe), while `LTRIGGER/RTRIGGER` (0x100/0x200) are L2/R2 for
   paired controllers; the plain fallback reports Vita L/R on `LTRIGGER/RTRIGGER`.
4. Map canonical bits to both raylib enums in the portable core: CROSS =
   KEY_SPACE/RIGHT_FACE_DOWN, CIRCLE = KEY_BACKSPACE/RIGHT_FACE_RIGHT, SQUARE =
   KEY_Z/RIGHT_FACE_LEFT, TRIANGLE = KEY_X/RIGHT_FACE_UP, D-pad arrows/LEFT_FACE_*,
   L/R = Q/E/TRIGGER_1, SELECT/START = TAB/ESCAPE/MIDDLE_LEFT/RIGHT, L2/R2/L3/R3 =
   shift/ctrl/TRIGGER_2/THUMB.
5. Sticks: `raw<128 ? (raw-128)/128 : (raw-128)/127` for exact ±1, deadzone 0.2
   per-axis (zeroing, no rescale), Y down positive; triggers -1 released (`lt/rt`
   analog or L2/R2 bit → [-1..1]).
6. Touch: enable front sampling at init, map with the panel's active area
   `(raw-min)*screen/(max-min+1)` clamped, store panel info per panel, front points
   first, rear opt-in appended with id+16, cap at 8, inactive slots `(0,0)`/id -1.
   raylib 6.2 has no `IsTouchDown`; use `GetTouchPointCount() > 0`.

**Verify** — host `test_input` (raw injection: mapping both ways, deadzone/signs,
touch mapping incl. skewed panel, rear/cap/reset); hardware `input_spike` +
`core_input_gamepad`/`core_input_touch` logs (sampling ret, port info, panel info,
sticks rest 128, `available(0)=1 name=PS Vita axisCount=6`).

**Pitfalls** — don't assume front/rear panels share panel info (rear Y active area
differs); `sceCtrlPeekBufferPositiveExt2` returns the buffer count (1), not just 0;
take one snapshot at init or `IsGamepadAvailable(0)` is false before the first
`BeginDrawing`; PS TV/DS3/DS4 and the Ext2 L/R bit choice need a manual press pass.
