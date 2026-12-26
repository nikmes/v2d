# Agent rules for v2d

Read `docs/design.md` and the active sprint in `docs/sprints/` before changing code.

## Checks

- Host tests: `cmake --preset host && cmake --build --preset host && ctest --preset host`
- Vita build: `cmake --preset vita && cmake --build --preset vita` (VitaSDK in `$VITASDK`;
  the local SDK is `/home/psvita/vitasdk`).
- No-OpenGL guard: `scripts/check_no_gl.sh` must pass for the Vita binary/archive.
- Compatibility ledger: `python3 tools/gen_compat_ledger.py --check` (regenerate with
  `python3 tools/gen_compat_ledger.py` after changing `include/raylib.h` or `include/v2d.h`).
- Before marking a task done: mark it done in the sprint file and record the evidence
  (test name, bench number, or hardware note).

## Hard rules

- **Native SceGxm only.** No OpenGL, GLES, EGL, vitaGL, SDL graphics or PVRTC/GL shader
  wrappers in the library. The rendered path is `sceGxm*` plus our own code.
- **Do not copy code from OpenSK-Vita.** That repository has no licence (all rights
  reserved); it is a design/measurement reference only. Write our own implementation.
- **Third-party code** must be public-domain or permissive and keep its licence text:
  stb_image, stb_truetype, stb_rect_pack, dr_wav, dr_mp3, stb_vorbis, qoa. No GPL.
- **Never commit** Sony SDK files, `libshacccg.suprx`, game data, or generated GXP
  binaries. Shader blobs are build products.
- **No allocation, no locks, no file I/O in the frame path.** Frame data comes from the
  frame rings/arenas; the audio mixer allocates and locks nothing.
- **Draw order is painter's order.** The batcher may merge only consecutive draws with
  the same state; it must never reorder draws.
- **Public headers** live in `include/`; internal symbols are `static` or `v2d__`-prefixed.

## Evidence and hardware

- Speed and pictures count only from a physical Vita. The host build and Vita3K verify
  logic/structure only. When a claim is unverified, say so.
- Record device, firmware, clocks and build id with every measurement
  (`docs/plan.md` § verification).
- Never send VitaCompanion `destroy` or `reboot`; keep the console reachable.
- If hardware is unavailable, finish everything that is not blocked and list what still
  needs an on-device check.

## Documentation

Keep `docs/design.md` (behaviour), `docs/plan.md` (status/milestones) and the sprint
file in step with the code. Decisions that change a documented choice are recorded in
the design doc's decision list.

**Every sprint must also update:**

- `docs/lessons-learned.md` — add `LL-NNN` entries for any finding that changes how we
  build, verify or measure (with the evidence that proves it).
- `docs/recipes/` — add or update a recipe for each reusable technique or hardware
  gotcha (link the matching `LL-NNN` from the recipe and vice versa).
- `docs/skill/psvitadeveloper/` — copy anything that generalizes beyond v2d into the
  skill draft, with a source tag (`[measured: ...]`, `[public: ...]`, `[derived]`,
  `[practice]`).

A sprint is not done until both are updated or explicitly noted as "no new lessons or
recipes" in the sprint file.
