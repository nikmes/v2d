# Recipe — host GXM mock test for the real gfx files

**When:** you need to verify GXM program/state/submit logic without a Vita (S02).

## Structure

- `tests/gxm_mock/include/psp2/gxm.h` — minimal shadow header (types, enums, prototypes
  used by the GXM-only gfx files). Do **not** include the real VitaSDK header.
- `tests/gxm_mock/gxm_mock.c` — implementations that record calls and validate:
  - patcher register/unregister/create/release arguments;
  - vertex-program attribute formats, component counts, offsets within stride;
  - fragment-program blend presence (NULL vs blend info);
  - `SetVertexProgram`/`SetFragmentProgram`/`SetVertexStream`/viewport call counts;
  - uniform reserve before `SetUniformDataF`, correct default buffer for `uScreen`
    (vertex) vs `uClearColor` (fragment);
  - stream and index pointers inside registered buffers (`gxm_mock_register_buffer`);
  - draw primitive/index format, non-null program/stream/index data, index count limit.
- `tests/gxm_mock/gxm_mock.h` — test API: reset, register buffers, error count/last error,
  draw count/info, call counts, VP layout query, last uniform values.
- Real files compiled against the mock: `src/gfx/vita/v2d_gfx_program.c`,
  `v2d_gfx_state.c`, `v2d_gfx_submit.c` (define `V2D_GXM_MOCK=1`).
- Host-side logging: mock (or the test) defines `v2d__gfx_log`.

## Steps

1. Keep `src/gfx/vita/*.c` including only `<psp2/gxm.h>`, `<stdint.h>`, core headers
   (`v2d_batch.h`, `v2d_vertex.h`) and `v2d_gfx.h`. No `v2d_vita_internal.h`, no
   `psp2/kernel/*`, no `psp2/shacccg.h`.
2. In `tests/CMakeLists.txt`, build `test_gxm_mock` with the mock include directory
   **before** the others, plus the three real gfx sources and `gxm_mock.c`.
3. In the test: reset mock → `v2d__gfx_programs_init(patcher, &shader_set)` → assert no
   errors, expected VP count/strides/attributes and blend counts → build a `V2dBatch`
   with clear + quads → register ring/IB/clear buffers → reset state, set viewport →
   `v2d__gfx_submit(...)` → assert stats, draw order/counts, stream/index pointers and
   uniform values → `v2d__gfx_programs_shutdown`.
4. To test state suppression, submit two RUN commands with the same program and assert
   `vp_set_calls` increases once.

## Verify

- `cmake --preset host && cmake --build --preset host && ctest --preset host` runs
  `test_gxm_mock` alongside the portable tests.
- Mock reports zero errors for a correct frame; `gxm_mock_last_error()` names the first
  violation when it fails.

## Pitfalls

- Include order matters: the mock `psp2/gxm.h` must shadow any real SDK header.
- The mock synthesizes shader parameters by name (`aPos`, `aUV`, `aColor`,
  `uScreen`, `aPosition`, `uClearColor`); add a name there when a new shader uses it.
- Mock handles are opaque pointers; do not dereference them in gfx code.
- Notification/display fencing is not mocked here — it is covered by `v2d_frame_sync`
  host tests and hardware.

## Code

`tests/gxm_mock/include/psp2/gxm.h`, `tests/gxm_mock/gxm_mock.{h,c}`,
`tests/test_gxm_mock.c`, `src/gfx/vita/*`.
