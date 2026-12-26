# GXM 2D transitions, colour grading and low-res effect benchmark (S23)

**When** you need cross-fades/dissolves/wipes between two textures, brightness/
contrast/saturation grading, or a measured low-resolution CRT path on SceGxm.

**Related lessons:** [LL-116](../lessons-learned.md#ll-116--2d-effect-fill-cost-record-vs-gpu-and-the-console-stall-workaround),
[LL-118](../lessons-learned.md#ll-118--low-resolution-crt-target-keeps-3-tap-effect-at-60-fps),
[LL-120](../lessons-learned.md#ll-120--gxm-two-sampler-transition-pipeline-and-shader-table-growth),
[LL-121](../lessons-learned.md#ll-121--transitiongrade-math-and-hardware-pixel-probes),
[LL-122](../lessons-learned.md#ll-122--s23-fill-cost-low-res-crt-grade-and-transitions-fit-60-fps).
**Related recipes:** [gxm-2d-effect-shader.md](gxm-2d-effect-shader.md),
[shacccg-runtime-shader-cache.md](shacccg-runtime-shader-cache.md).

## Prerequisites

- The fixed GXM pipeline from `gxm-2d-quad-pipeline.md`/`gxm-render-targets-and-blend-modes.md`.
- Hardware for shader compilation/cache and pixel probes; the console may be in the
  LL-055 stall state so use focused short builds.

## Steps

### 1. Transition shader (`shaders/transition_f.cg`)

Reuse `quad_v`; declare two samplers and two default-buffer uniforms:

```cg
half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,
           uniform sampler2D uTex : TEXUNIT0,
           uniform sampler2D uTex2 : TEXUNIT1,
           uniform float4 uTransition,
           uniform float4 uTexSize) : COLOR
```

- `uTransition=(kind, progress, time, 0)`; `uTexSize=(from width,height,0,0)`.
- NONE/unknown returns `to * vColor`; FADE = `lerp(from,to,progress)`; DISSOLVE uses
  `cell=floor(vUV*uTexSize.xy); h=frac(sin(dot(cell,float2(12.9898,78.233)))*43758.5453);`
  with `step(h,progress)`, forced to 0/1 at progress 0/1; WIPE_LEFT/RIGHT/UP/DOWN use
  `smoothstep(progress-0.01, progress+0.01, coord)` (or `1-` for left/up), also forced
  exact at 0/1. Mix premultiplied RGB and alpha, multiply `vColor` once.
- Avoid Cg reserved words (`row`, ...); keep progress/time math in `float`, convert once.

### 2. Grade shader (`shaders/grade_f.cg`)

Single tap `uTex`, uniform `uGrade=(brightness,contrast,saturation,0)`:

```cg
rgb = (rgb - 0.5) * contrast + 0.5;
rgb = rgb * brightness;
luma = dot(rgb, float3(0.299,0.587,0.114));
rgb = lerp(float3(luma,luma,luma), rgb, saturation);
```

Defaults `(1,1,1)` are identity; clamp each to `[0,2]` (NaN → 1) on the CPU; keep
alpha unchanged and multiply by `vColor`.

### 3. Pipeline wiring

- Shader table `V2D_SHADER_COUNT 7→9` (`transition_f`, `grade_f`), embedded via
  `V2D_CG_FILES`/`embed_shaders.py`; cache tag stays `v2d1`, first run compiles
  (measured `transition_f` 1868 B, `grade_f` 400 B) and later runs hit.
- Batch: `V2D_PROG_TRANSITION=5`, `V2D_PROG_GRADE=6` (`COUNT=7`). The 32-byte
  `V2dDrawCmd` cannot hold kind+2 textures+progress+time, so **kind lives in the
  existing `reserved` byte**; union `u.trans={texture,texture2,progress,time}`,
  `u.grade={texture,brightness,contrast,saturation}` (both 16 B; size assert holds).
  `v2d_batch_set_transition/texture2/grade` close runs on change; non-transition
  commands zero the fields; `program_uses_texture` includes TRANSITION/GRADE.
- GXM state: `texture2/texture2_epoch` + `v2d__gfx_state_set_texture2` calling
  `sceGxmSetFragmentTexture(ctx, 1, ...)`; count binds in `texture_switches`. Register
  `transition_f`/`grade_f` for all 6 blends; validate `uTex` sampler resource 0 and
  `uTex2` resource 1, `uTransition`/`uTexSize`/`uGrade` in container 14.
- Submit: for TRANSITION look up both handles (skip/log stale like other textured
  programs), bind unit 0 and 1, set vertex `uScreen`, fragment default buffer
  `uTransition` (kind from `c->reserved`) + `uTexSize` (from primary texture); draw
  static quad IB. GRADE binds texture, sets `uGrade` + `uScreen`; both count stats
  like normal textured runs.
- API: `v2d_transition_draw(from,to,src,dst,kind,params)` (`NULL` params → progress 1,
  time 0; progress clamp 0..1 NaN→0; NONE delegates plain `to` after validating both
  handles; unknown warns once→NONE; invalid/cube warns once and skips; same
  flip/dest rules as effects); `v2d_grade_draw(texture,src,dst,params)` (NULL →
  {1,1,1}; clamp 0..2 NaN→1; invalid/cube warns once). No allocation/lock/log on valid.

### 4. Tests

- Host `test_transition`/`test_grade` (34 total) cover fields/UVs/flips, defaults,
  clamping/NaN, NONE/unknown, warnings, blend/painter order/run splitting on
  progress/kind/texture2/texture/params, tiny-ring errors; `test_frame_alloc` includes
  both draws (0 allocations).
- GXM mock: accept texture index 1 with `texture2_binds`/`last_texture2`, know
  `uTex2` (resource 1), `uTransition`, `uGrade`; enlarge fragment-program table to 64
  (37 programs). Expected counts: `vp_count=2`, `without_blend=7`, `with_blend=30`,
  `fp_count=37`. Tests check both-unit binding caching, uniforms `{kind,progress,time,0}`
  / `{from w,h,0,0}` / `{b,c,s,0}`, and effect/grades/transition submit paths.

### 5. Example probes and focused builds

- `examples/raylib_effects -DV2D_EFFECTS_V21_ONLY=ON` renders a distinct flat second
  RT (`to = (200,80,40)`) and runs 16 checks: FADE start/mid/end (center
  `(128,128,128)→(164,104,84)→(200,80,40)`); DISSOLVE start/end + midpoint scan
  (`to=4050/8160`); WIPE_LEFT/RIGHT/UP/DOWN at 0.5 with left/right/top/bottom probes
  (e.g. WIPE_LEFT `(240,300)=(200,80,40)`, `(720,300)=(64,96,128)`); grade identity,
  saturation 0 (red `76,76,76`, yellow `226,226,226`, bg `90,90,90`), brightness 0.5
  (center 64, red 128), contrast 1.5 (bg `32,80,128`). Screenshots:
  `fx_transition_fade.png`, `fx_transition_dissolve.png`, `fx_transition_wipe.png`,
  `fx_grade.png` (960×544). Hardware run: `FX SUMMARY pass=16 fail=0`, clean shutdown.
- `-DV2D_EFFECTS_CHAIN_ONLY=ON` remains for the S22 chained-pass check; the default
  example compiles all sections (use focused modes on the stalled console state).

### 6. Bench routes 18–22 and low-res CRT

- `examples/bench_suite` adds `effect_crt_lowres` (480×272 source/target RTs, CRT at
  480 then 2× point `DrawTexturePro`), `grade`, `transition_fade/dissolve/wipe` over
  two persistent 960×544 source RTs → **27 route windows**. `-DBENCH_EFFECT_ONLY=ON`
  accepts routes 11–22 via `ux0:data/VITD00001/bench_route.txt` (warm-up 0, 300
  measured frames, same `BENCH` format).
- Measured 3-repeat medians (PCH-1000 fw 3.70, default clocks 333/222/111/111, build
  `v2d-824309a-20261226T151304Z`, same VPK sha, clean shutdown):

| Route | draw_avg_us | cpu_avg_us | wall_avg_ms | fps | draws / vertices / tex_sw |
|---|---:|---:|---:|---:|---|
| effect_crt_lowres | 366 | 16,584 | 16.61 | 60.2 | 1200 / 4200 / 600 |
| grade | 7 | 16,577 | 16.59 | 60.3 | 600 / 2100 / 300 |
| transition_fade | 8 | 16,577 | 16.60 | 60.2 | 600 / 2100 / 600 |
| transition_dissolve | 8 | 16,593 | 16.61 | 60.2 | 600 / 2100 / 600 |
| transition_wipe | 8 | 16,597 | 16.61 | 60.2 | 600 / 2100 / 600 |

  Low-res CRT restores 60 fps vs full-screen CRT 24.28 ms/41.2 fps; transitions need
  two texture binds per frame but stay single-tap; grade is single-tap. Focused
  single-route launches avoid the console LL-055 long-run stall.

## Verify

```sh
cmake --preset host && cmake --build --preset host && ctest --preset host
cmake --preset vita && cmake --build --preset vita
bash scripts/check_release.sh
# focused V21: configure build with -DV2D_EFFECTS_V21_ONLY=ON, build
#   examples/raylib_effects/v2d_effects.vpk, deploy, expect FX SUMMARY pass=16 fail=0
# focused bench: -DBENCH_EFFECT_ONLY=ON, build bench333, write route 18..22 to
#   ux0:data/VITD00001/bench_route.txt, launch, concatenate run-1/2/3 logs,
#   python3 tools/bench_report.py run-*.log
```

## Pitfalls

- The 32-byte command cannot fit five transition values; use `reserved` for the kind
  rather than growing the command (LL-120).
- `uTex2` must be sampler resource index 1; mock `SetFragmentTexture` now accepts 0/1,
  and mock fragment-program storage must fit 37 programs (64 slots).
- Wipe soft edges at progress 0/1 must be clamped to exact all-from/all-to; probes use
  interior coordinates away from the edge.
- Deterministic dissolve hashes `floor(uv*uTexSize)` in source texels; scan a coarse
  grid at progress 0.5 to prove a mixed mask and save the screenshot.
- Long full examples/bench suites may hit the LL-055 stall; use focused V21/chain/
  single-route builds and restore device option files you touched.
