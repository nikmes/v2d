# Recipe: release gate, versioning/tag and skill promotion

**When** shipping a native Vita library/app (v1.0 or later) and promoting a reusable agent
skill built during development.

**Steps**

1. **Version**: one header macro (`V2D_VERSION_STRING`) + `project(... VERSION ...)` in
   CMake; keep VPK version separate (`01.00`). `test_version` checks the macro.
2. **Release gate script** (`scripts/check_release.sh`): host `cmake --preset host` build +
   `ctest --preset host --output-on-failure`; `scripts/check_no_gl.sh`;
   `tools/check_api_docs.py`; `scripts/check_vpk.py` over every built example VPK
   (require `0 error(s), 0 warning(s)`); frame invariant `sceGxmFinish` only inside
   `v2d__gxm_shutdown` (scan source function body); host `--wrap=malloc` zero-allocation
   frame-record test.
3. **Release notes** (`docs/release-notes-v1.0.md`): highlights, tested environment
   (device/fw/clocks/build id, SDK), `libshacccg.suprx` requirement, measured performance
   table, soak results, known limitations (link `docs/api.md` absent list), NOTICE/licence,
   manual checklist (audio audibility, suspend/resume, skill load).
4. **Hardware on the release build**: 300 s music+SFX soak (`audio_soak`) and 300 s mixed
   sprite/text/resource-churn soak (`stress_soak`: 1500 sprites + 15 text lines + texture/
   RT/font create/unload every 10 s; log stats every 600 frames, expect baseline
   texture/font/pool counters at each sample, flat memory, clean close). Record build id,
   clocks, device/fw.
5. **Commit then tag**: commit the release tree, rebuild so the logged build id carries the
   release commit rev, re-run checks, then `git tag -a v1.0 -m "v2d 1.0.0"`; verify
   `git describe` and clean status. Never tag with red checks.
6. **Skill promotion**: keep the repo draft self-contained (`SKILL.md` + `references/*.md`,
   YAML frontmatter `name`/`description`, no repo-relative links/`..`/TODO, `SKILL.md`
   links every reference). `scripts/install_skill.sh` validates those rules, copies the
   directory to `~/.kimi-code/skills/<name>/`, and `diff -r` repo vs installed; run it,
   then start a new session to see the skill in the catalog.

**Verify** — `check_release.sh` prints OK; release notes/sprint notes contain soak lines
with 0 errors and flat counters; `git tag -l` shows `v1.0` on the verified commit;
`scripts/install_skill.sh` prints validation OK and copies match; skill appears in the
session skill catalog.

**Pitfalls** — don't reuse pre-release build logs as release evidence; a running app's log
is partial (fetch after close); `check_vpk.py` title IDs need 4 letters + 5 digits; keep
installed skill in sync after any SKILL.md edit (`install_skill.sh` again); skill loading
happens at session start.
