# Release and publishing checklist (native Vita library/app)

1. **Versioning:** bump the library/app version in one header macro and CMake (`1.0.0`),
   keep VPK version (`01.00`), verify `v2d_version()`/build id logs.
2. **Release notes:** features, tested environment (device/firmware/clocks/VitaSDK),
   `libshacccg.suprx` requirement and search paths, build/template/deploy instructions,
   measured performance table with conditions, known limitations (fixed shader family/no
   3D, text static buffers/page-0 queries, RGBA8 uploads/8-bit image formats, audio formats
   and absent stream API, no mouse/gestures, screenshot blocking, relative path policy,
   benchmark-only clock opt-in), third-party NOTICE, manual verification checklist.
3. **Release gate script:** host tests, no-GL symbol scan, API-doc completeness, VPK checks
   for all examples/template, and frame-path invariants (`sceGxmFinish` only in shutdown,
   representative frame record allocates nothing). Run on a clean tree; every check green
   before tagging.
4. **Hardware release evidence:** final-build logs for the soaks/examples with device,
   firmware, clocks and build id; don't reuse older-build numbers as the release build.
5. **Tag:** commit the release tree first, rebuild so the build id shows the release
   commit, then create an annotated tag (`git tag -a v1.0 -m "..."`); verify `git describe`
   and clean `git status`. Never tag with failing checks.
6. **Skill promotion:** the skill draft is kept self-contained (`SKILL.md` + `references/`,
   no repo-relative links/`..`, frontmatter `name`/`description`), installed by copying to
   `~/.kimi-code/skills/<name>/`, and validated by frontmatter/links check + `diff -r`
   against the repo copy. Skill loading happens at session start; record load confirmation.

## Release gate additions (S18)

- `scripts/check_release.sh` now also runs `python3 tools/bench_report.py --self-test`
  before the API/ledger/VPK checks; host tests are 30 (new `test_profiling`). Default
  release builds keep 46 example VPKs; profiling variants (`build/vita-prof`) are not
  part of the default VPK gate. the API reference documents 568 public functions and the
  generated ledger reports 29 v2d native extensions (raylib ledger unchanged 515/630,
  115 absent). `[measured: v2d S18]`

## Release gate additions (S21, v2.0 freeze)

- Host tests are 32 (new `test_effect`); the API reference documents 569 public
  functions and the generated ledger reports 30 v2d native extensions (raylib ledger
  unchanged 515/630, 115 absent). Default release builds now produce 47 example VPKs
  (new `raylib_effects` example); profiling variants remain outside the default gate.
  The v2.0 API stability policy lives in its own doc and is linked from the API
  reference. Tag `v2.0` after the release commit is rebuilt so the build id reflects it,
  and verify `git describe`/clean status. `[measured: v2d S21]`

## Release gate additions (S22, v2.0.1 patch)

- S22 adds no public API change (patch release 2.0.1): the gate counts remain 32 host
  tests, 569 documented public functions, 515/630 raylib ledger + 30 v2d native
  extensions and 47 default example VPKs. New tooling-only options
  (`BENCH_EFFECT_ONLY`, `V2D_EFFECTS_CHAIN_ONLY`) are off by default and do not add
  release VPKs. Record focused-mode hardware evidence with the focused VPK sha/build id
  and keep the default VPKs green in `check_release.sh`; tag `v2.0.1` after rebuilding.
  `[measured: v2d S22]`

## Release gate additions (S23, v2.1.0 minor)

- v2.1.0 is the first additive minor after the v2.0 freeze: 34 host tests, 571
  documented public functions, 32 v2d native extensions, raylib ledger unchanged
  515/630 (115 absent), 47 default VPKs, bench suite 27 route windows, shader table 9
  blobs / 7 program kinds / 37 fragment programs. New APIs
  (`v2d_transition_draw`, `v2d_grade_draw`) are additive; no existing layout or
  signature changes. `check_release.sh` must stay green; tag `v2.1` after rebuild.
  `[measured: v2d S23]`

## Patch release for port integration (S24, v2.1.1)

- When a sprint only wires existing APIs into sibling game ports, keep it a patch:
  bump `V2D_VERSION_STRING` and the CMake project version, write `v2.1.1` release
  notes covering port evidence, and leave 34 host tests, 571 documented functions,
  515/630 + 32 extensions, 47 default VPKs and 27 bench routes unchanged. Ports live
  outside the v2d repository, so record their build ids/logs/screenshot paths in the
  release results and hardware doc, not as committed assets. `[measured: v2d S24]`


## Additive raylib-surface minor (S25, v2.2.0)

- Adding raylib functions/types to the public header is a minor release: v2.2.0 adds
  `Shader`, `ShaderLocationIndex`, `ShaderUniformDataType`, `ShaderAttributeDataType`,
  `RL_MAX_SHADER_LOCATIONS` and 12 shader functions. Counts: 35 host tests, 583
  documented functions, ledger 527/630 + 32 v2d extensions (103 absent, 19 baseline
  types absent), 48 default VPKs, 28 bench route windows; fixed program/fragment counts
  stay 7/30/37 and `V2dDrawCmd` stays 32 bytes. `check_release.sh` must stay green;
  update `api.md`, `api-stability.md`, regenerate the ledger and tag `v2.2`. `[measured:
  v2d S25]`
