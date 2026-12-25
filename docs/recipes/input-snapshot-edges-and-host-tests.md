# Recipe: input snapshot, frame-guarded edges and host raw injection

**When** a raylib-style input API (press/release edges, key queue, touch list) must be
tested on the host and polled once per frame on device.

**Steps**

1. Model raw input as a portable struct (`V2dInputRaw`: per-port ready/pad bits +
   lx/ly/rx/ry/lt/rt, timestamp, touch reports with panel/id/x/y). Platform builds it
   from `sceCtrl`/`sceTouch`; tests build it directly. No platform header in the core.
2. Core state: `cur`/`prev` per port, `frame_open`, `polled`. Public queries read
   `cur`/`prev` only.
3. Frame guard: `frame_begin()` — if no frame is open, move `prev = cur`, open frame,
   return "needs poll"; if the snapshot was already taken by a between-frame
   `PollInputEvents`, return "no poll needed". In-frame `PollInputEvents` re-polls raw
   against the same `prev`, so edges survive. `frame_end()` closes the frame.
4. `update(raw)`: if no frame is open, it opens one and copies `prev = cur`; compute
   `pressed = down & ~prev`, `released = prev & ~down`; map keys/gamepad buttons;
   rebuild the 16-entry key queue (FIFO, 0 when empty) and `GetGamepadButtonPressed`
   (reset each poll); normalise sticks/deadzone and triggers; build the touch list
   (front first, rear id+16, cap 8, inactive slots reset); refresh the public
   `V2dInputState`.
5. Exit key: core stores `exit_key` (default `KEY_ESCAPE`; `KEY_NULL` disables) and
   `v2d__input_exit_requested()` = `exit_key != 0 && IsKeyPressed(exit_key)`; the
   platform `WindowShouldClose()` ORs it with the close flag.
6. Host tests drive `v2d__input_frame_begin()` / `v2d__input_update()` /
   `v2d__input_frame_end()` (or `update()` alone for a between-frame poll): assert
   every mapping both ways, edges across frames, in-frame/between-frame re-poll,
   queue order/cap, deadzone/clamp/signs, triggers, multi-gamepad, touch mapping,
   exit key and snapshot fields.
7. Platform init: call the core init, configure sampling/panels, then poll once so
   queries are valid before the first `BeginDrawing()`.

**Verify** — `ctest --preset host --output-on-failure` (`test_input`); hardware log
`available(0)=1 name=PS Vita axisCount=6`, heartbeats with `pad=0x00000000 axis=(0,0,0,0)`.

**Pitfalls** — polling twice per frame must not erase `IsKeyPressed` (use the fixed
`prev` grid); `IsKeyReleased` needs `prev.key_down`; mapping gamepad 1..3 buttons must
not set `IsKeyDown` (keys are port 0 only); out-of-range queries return raylib
defaults (false/0/-1, triggers -1 when unavailable); `GetTouchPosition(index>=8)`
returns `(-1,-1)` with one warning.
