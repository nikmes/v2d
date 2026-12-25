# Recipe — Pixel-exact scissor on GXM with the stencil buffer

**When:** you need a rectangular pixel clip (raylib `BeginScissorMode`) on a GXM target.
GXM has no pixel-rect scissor; `sceGxmSetRegionClip` only clips 32×32 tiles. Requires a
depth/stencil surface with stencil (we use S8D24 tiled, background depth 1.0, stencil 0).

## Steps

1. **Depth/stencil surface** bound in `sceGxmBeginScene(..., &depth_surface)`
   (`SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24`, `SCE_GXM_DEPTH_STENCIL_SURFACE_TILED`, stride
   aligned to 32, uncached MAIN, background depth 1.0, background stencil 0). A NULL
   depth surface makes draws fail with `0x805B001F`.
2. **Scene state** (`v2d__gfx_state_apply_scene`): cull NONE, `TWO_SIDED_ENABLED`, front
   and back depth write DISABLED, front and back depth func ALWAYS, front and back
   stencil `ALWAYS/KEEP` compare 0xFF write 0xFF, front and back stencil ref 0.
3. **Batch recording:** `v2d_batch_set_scissor` clamps the rect to the screen, suppresses
   an identical repeat, closes the open run, appends two raw quads to the per-frame
   vertex ring (full screen, then the clamped rect; colour `(0,0,0,0)`, identity camera)
   and records `V2D_CMD_SCISSOR_SET {first_vertex, vertex_count=8, scissor[4]}`.
   `v2d_batch_clear_scissor` closes the run and appends `V2D_CMD_SCISSOR_OFF`.
4. **Submit:** for `SCISSOR_SET`:
   - `sceGxmSetFrontStencilRef(ctx, 0)` (and back), `ALWAYS, KEEP, KEEP, REPLACE`
     (compare 0xFF, write 0xFF) on front and back; draw helper quad 1 (full screen,
     6 indices from the static quad IB).
   - ref 1, same stencil state; draw helper quad 2 (rect) from `first_vertex + 4`.
   - `EQUAL, KEEP, KEEP, KEEP` (compare 0xFF, write 0x00) on front and back.
   `SCISSOR_OFF` restores `ALWAYS, KEEP, KEEP, KEEP` (compare 0xFF, write 0xFF).
   The helper draws use the normal premultiplied solid program (blend ONE /
   ONE_MINUS_SRC_ALPHA), so color stays unchanged; the `ATTR` colour is zero.
   Reserve the vertex default uniform + set `uScreen` for the helper draws like any
   solid run. Stats count the two draws (8 vertices).
5. **Host mock:** `test_gxm_mock` asserts the order of stencil calls, ref values per
   event, 4 events per scissor sequence, helper draw/vertex counts and both-face state.
6. **Framebuffer probe:** clear black, draw red full screen, `BeginScissorMode(200,100,
   300,200)`, draw blue full screen, `EndScissorMode`. Expected: `pixel0=0xFF0000FF`,
   `probe_100_100=0xFF0000FF`, `center=0xFFFF0000`, `probe_700_400=0xFF0000FF`.

## Verify

Hardware `hello_scissor` (Vita 0x10000, fw 3.70):
`framebuffer check: ... pixel0=0xFF0000FF probe_100_100=0xFF0000FF center=0xFFFF0000
probe_700_400=0xFF0000FF`; `stats: draws=3000 vertices=11400 commands=3000 frames=600`;
60 fps, clean shutdown.

## Pitfalls

- The static quad IB must be `(0,1,2, 1,3,2)` — `(0,1,2, 2,3,0)` is a bowtie that makes
  the mask wedge-shaped and leaves holes (LL-018).
- Do **not** use a fragment-program blend variant with
  `colorMask = SCE_GXM_COLOR_MASK_NONE` for the helper quads: on hardware it painted
  opaque black (`0xFF000000`) over the area (LL-019). Transparent premultiplied vertices
  with the normal program are verified clean.
- Set stencil state for **both** front and back faces (`TWO_SIDED_ENABLED`); a face whose
  state was never set can be selected by winding (LL-020).
- Helper quads must live in the same per-frame vertex ring as other draws; a shared
  scratch buffer would race with frames still in flight.
- `writeMask = 0x00` on the active scissor state prevents scissored draws from changing
  the mask; `SCISSOR_OFF` restores `ALWAYS` so later draws are unmasked.
