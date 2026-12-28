# Porting desktop/PlayOS visual polish to a v2d Vita build

**When** — a game already has a single shared `main.c` with one platform's visual polish
(backdrop resolution, lightmap downscale, glow, vignette, dust, fog, post-process pass) and
you want the same look on the v2d Vita build without forking the source. Jungle cave
sprint-004 (PS Vita visual polish) is the reference implementation.

**Prerequisites** — shared source with platform guards (`CAVE_PLAYOS`/`CAVE_VITA`), a
`vita/` CMake project that compiles the same `main.c`, v2d 2.2.0 with `v2d_grade_draw` /
`v2d_effect_draw`, a physical PCH-1000 (or testkit) with VitaCompanion, and the full
evidence/measurement discipline (device, fw, clocks, build id).

**Steps**

1. **Reuse the existing blocks, widen the guards.** Do not re-implement the polish for
   Vita. Change `#if defined(CAVE_OTHER)` to `#if defined(CAVE_OTHER) || defined(CAVE_VITA)`
   on the authored blocks (HD backdrop define + log, `GLOW_TEX_N`, `FOG_W/H`, vignette/dust
   block, init/unload/call sites) and keep the existing build switches
   (`CAVE_HD_BACKDROP`, `CAVE_LIGHT_DOWNSCALE`, `CAVE_POST`). Add the platform-specific
   bits only where the helper is other-platform-only (e.g. a `CAVE_VITA` branch for screen
   bounds instead of `cave_playos_screen_bounds`). See LL-134.
2. **Vita CMake options:** add `CAVE_HD_BACKDROP` (ON), change `CAVE_LIGHT_DOWNSCALE`
   default to `1` and validate `1..3`, add `CAVE_POST` (OFF), define each as
   `0/1` on the target. Mirror the lightmap shim `make_falloff`:
   `#if CAVE_LIGHT_DOWNSCALE <= 1` -> `128`, else `64`.
3. **Post-process pass (optional):** in `vita/vita_post.c/.h` render the scene into a
   480x272 RT. v2d rejects nested `BeginTextureMode`, so `rlpspBeginLight2D` must call
   `EndTextureMode()` before binding the light RT and `rlpspEndLight2D` must resume the
   scene RT (`vita_post_resume_scene()`), then composite multiplied. While post is active,
   make the cameras logical: screen camera zoom 1, world camera PSP-style
   (`offset=(VW*S/2,VH*S/2)`, `zoom=ZOOM`). `vita_post_end()` ends the RT and blits 2x to
   960x544 with `v2d_grade_draw` (or `v2d_effect_draw`); v2d RTs are top-down so the source
   rect is `{0,0,480,272}` (no PlayOS flip). Keep `CAVE_POST=0` as the default path. See
   LL-134.
4. **Measure real GPU load before trusting 60 fps:** build `CAVE_VSYNC=0` +
   `CAVE_PROFILE=ON` (v2d profiling spans) and read the `PROF` line (`submit_ms` ~ GPU work;
   vsync-locked `STATS` hides it). If decorative additive fill (wide glow rings) pushes the
   frame over ~16 ms, adapt the ring geometry for Vita (e.g. 2 rings with a modestly wider
   outer ring keeping the 128x128 texture) while leaving the other platform untouched. See
   LL-135.
5. **Boot cost:** time init phases with `GetTime()` (`BOOT` log lines) and compute
   `boot_ms = (STAT_avg - STATS_avg) * frames`. NPOT textures (e.g. 512x272) upload as
   linear with a CPU mip chain padded to 512x512 (~112 ms / 1.4 MB each vs ~39 ms / 175 KB
   for swizzled 256x128). Record the delta and keep the HD-off switch as the rollback. See
   LL-136.
6. **Probes:** use the fixed-seed, frame-indexed clock (`t = frame/60.0f`) so screenshots
   at the same frame are comparable; probe texel grid (edge steps), vignette corners, glow
   radial profile and HUD glyph luminance; capture the fallback arm at the same frame for
   parity. See LL-137.
7. **Single-source regression:** PSP default/`CAVE_TEST`/`TITLE_TEST` builds 0 warnings,
   PSP preprocessed source has 0 `CAVE_VITA`/`vita_`/`v2d_`/`cave_playos_` tokens; verify
   the other platform by guard-diff (list every `CAVE_VITA` mention and check it is a
   widened guard or an own-platform arm) when its SDK/toolchain is not accessible.

**Verify**

```sh
# default polished build (HD backdrop, lightmap downscale 1, two-ring 128 glow, fog/vignette/dust)
cmake -S vita -B build-vita-capture -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=$V2D_DIR -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
# logs: BACKDROP layers 512x272 scale=2, LIGHT2D target 480x272 downscale=1 ready=1 fallback=0,
#       STATS frames=600 vsync=1 avg_ms=16.663 fps=60.01, COUNT ... cdram=7126796/33554432,
#       render targets: live=0, shutdown: complete
# uncapped GPU work: -DCAVE_VSYNC=0 -DCAVE_PROFILE=ON -> PROF ... submit_ms=11.7, STATS avg_ms=14.337
# post arm: -DCAVE_POST=ON -> POST scene 480x272 ready=1, STATS avg_ms=16.667 fps=60.00, cdram=8201996
# fallbacks: -DCAVE_HD_BACKDROP=OFF -> BACKDROP layers 256x128 scale=1; -DCAVE_LIGHT_DOWNSCALE=2 -> 240x136
# lights off: -DCAVE_LIGHTS=0 -> builds and runs at 60 fps
```

**Pitfalls**

- Nested `BeginTextureMode` is ignored in v2d ("RT: nested BeginTextureMode ignored") — end
  the scene RT before the light RT and resume it after (LL-134).
- A v2d RT's `scenesPerFrame=2` is the GXM scene ring over one shared color buffer; the
  resumed scene RT keeps its pixels, and two begins per frame are within the limit.
- A post pass that forgets the logical cameras renders 2x too large into the 480x272 scene
  RT; the final 2x blit is the only place the display scale applies (LL-134).
- Do not judge headroom from a vsync-locked `STATS`: the pre-polish baseline was 11.3 ms
  uncapped while reporting 16.65 ms, and the PlayOS 1.15r third glow ring cost ~6 ms extra
  (LL-135).
- NPOT background textures are expensive at boot on Vita; measure bake vs upload before
  deciding the default (LL-136).
- Lightmap RT/falloff/glow allocations count in CDRAM (`COUNT cdram=...`); unload everything
  and require `render targets: live=0`, `textures: live=0`.
