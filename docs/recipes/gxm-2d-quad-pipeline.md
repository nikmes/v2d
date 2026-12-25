# Recipe — 2D quad pipeline: packed vertices, rings, batcher and submit

**When:** adding 2D primitives/sprites to a native GXM renderer (S02 onward).

## Steps

1. **Vertex layout (12 B):** `V2dVertex { int16 x,y; uint16 u,v; uint8 r,g,b,a; }`
   (`_Static_assert(sizeof == 12)`). Position is 1/16 pixel (`v2d_s16_subpixel` rounds
   and clamps); uv is IEEE f16 (`v2d_f16_from_float`); colour is straight RGBA converted
   to premultiplied (`(c*a+127)/255`). `v2d_vertex_set` packs one vertex.
2. **Static quad index buffer:** `V2D_BATCH_MAX_QUADS = 16000` (max index 63,999 < GXM's
   64,000 16-bit limit), vertices TL,TR,BL,BR and triangles `(4i, 4i+1, 4i+2)` +
   `(4i+1, 4i+3, 4i+2)` sharing the TR–BL diagonal, 192,000 B allocated once in uncached
   MAIN, built by `v2d_batch_build_quad_ib`. Every run reuses the same IB from index 0
   because the vertex stream pointer is advanced to the run's first vertex.
3. **Per-frame rings:** one uncached-MAIN block with 3 segments × (1 MiB vertex + 64 KiB
   command); segment `(frame-1) % 3` matches the `begin_frame` wait on frame `f-3`. Reset
   the segment arena at `BeginDrawing` after the wait.
4. **Batcher (`src/core/v2d_batch.c`):** keep one open run keyed by `(program, blend)`;
   `add_quad` appends 4 vertices (48 B) and merges consecutive same-state quads; flush on
   state change, 16,000-quad cap, `v2d_flush`, or before `clear`. `clear` closes the run
   and appends a CLEAR command. Commands are 32 B (`kind, program, blend, first_vertex,
   vertex_count, quad_count, clear_color[4]`). Ring full sets an error and drops; log once.
5. **Shaders:** `quad_v` reads `aPos` (S16×2 raw float, divide by 16), `aUV` (F16×2) and
   `aColor` (U8N×4), applies `uScreen = (2/w, -2/h, -1, 1)` from the vertex default
   uniform and outputs `POSITION`/`TEXCOORD0`/`COLOR0`; `solid_f` returns `COLOR0`.
   `clear_v`/`clear_f` stay as the full-screen triangle + `uClearColor`.
6. **Program/state cache (`src/gfx/vita/`):** program table keyed `[kind][blend]` —
   clear (blend none = `blendInfo NULL`), solid × {none, normal (ADD/ADD, ONE,
   ONE_MINUS_SRC_ALPHA)}. State cache skips duplicate VP/FP/stream/viewport/texture sets.
7. **Submit once in `EndDrawing`:** walk commands; CLEAR → set clear program, reserve
   fragment default uniform, `sceGxmSetUniformDataF(uClearColor)`, set clear triangle
   stream, draw 3 indices; RUN → set quad/solid program, reserve vertex default uniform,
   set `uScreen`, set stream = segment base + `first_vertex*12`, draw `quad_count*6`
   indices from the static IB. Count draws/vertices/commands and log `stats:` at shutdown.

## Verify

- Host: `test_vertex`, `test_ring`, `test_batch`, `test_gxm_mock`.
- Hardware (`examples/hello_pipeline`): clear `(0x20,0x60,0xA0,0xFF)` + red quad
  `(380,200,200,150)` → framebuffer `pixel0=0xFFA06020`, `center=0xFF0000FF`;
  `stats: draws=1200 vertices=4200 commands=1200 frames=600`; 60 fps; clean shutdown.

## Pitfalls

- 16-bit indices must be < 64,000: 16,000 quads max, so the vertex ring segment must be
  1 MiB (a 16k-quad run is 768,000 B).
- Do not write `uScreen`/`uClearColor` into the wrong default buffer: GXM reserves a new
  default buffer per draw/run; reserve after setting the program.
- `ClearBackground` is a recorded command; it clears in sequence, so a clear after draws
  erases them (matches immediate semantics).
- Keep `src/gfx/vita/*` free of Vita-only headers so the mock test can compile the real code.
- Never use `(0,1,2, 2,3,0)` for TL,TR,BL,BR quads: the triangles use different diagonals
  (bowtie) and leave the right-middle wedge uncovered (LL-018). `test_batch` asserts the
  pattern.
- Fixed 4-point framebuffer probes can miss a wedge; dump a row/column when a pixel
  expectation disagrees (LL-021).
- Texture runs extend the key to `(program, blend, texture)`; the RUN command's union
  slot carries the texture handle and solid/clear runs record 0 (LL-026).

## Code

`src/core/v2d_vertex.*`, `v2d_ring.*`, `v2d_batch.*`, `shaders/quad_v.cg`,
`solid_f.cg`, `src/gfx/vita/v2d_gfx_*`, `src/platform/vita/v2d_vita_gxm.c`.
