# v2d documentation

v2d is a native SceGxm 2D game library for PS Vita homebrew: raylib-compatible 2D API,
fixed 2D rendering pipeline, TrueType text, software-mixed audio and console input.

- [design.md](design.md) — architecture, decisions, API surface, memory and conventions
- [getting-started.md](getting-started.md) — end-to-end guide from an empty machine to a running VPK: template, deploy, assets/paths, audio, input, logging, debugging, profiling
- [api.md](api.md) — complete public API reference, quick start, compatibility and absent list
- [api-stability.md](api-stability.md) — v2.0 API freeze: public surface, semver/ABI/deprecation policy and out-of-scope list
- [raylib-compat-ledger.md](raylib-compat-ledger.md) — generated per-function compatibility ledger against raylib 6.5-dev (implemented / absent backlog)
- [release-notes-v1.0.md](release-notes-v1.0.md) — v1.0 highlights, measured performance, limitations
- [release-notes-v1.1.md](release-notes-v1.1.md) — v1.1 compat fixes (font-page DrawTexturePro, sound aliases, 8 music streams, wall frame time) and Galaga port validation
- [release-notes-v1.2.md](release-notes-v1.2.md) — v1.2 AudioStream push API, double-buffered audio output fix, METracker port validation
- [release-notes-v1.3.md](release-notes-v1.3.md) — v1.3 2D shapes texture, image and font-data gaps
- [release-notes-v1.4.md](release-notes-v1.4.md) — v1.4 audio wave/stream/processor gaps and underrun fix
- [release-notes-v1.5.md](release-notes-v1.5.md) — v1.5 core/files/system gaps (data utilities, directories, callbacks, virtual cwd)
- [release-notes-v1.6.md](release-notes-v1.6.md) — v1.6 window/input/desktop gaps (gestures, virtual mouse, clipboard, input helpers)
- [release-notes-v1.7.md](release-notes-v1.7.md) — v1.7 profiling/benchmarking infrastructure (spans, HUD, bench runner/report, tool detection)
- [release-notes-v1.8.md](release-notes-v1.8.md) — v1.8 2D renderer CPU performance (direct packed-vertex emitter, fast shapes/sprites/text, primitive-split bench routes)
- [release-notes-v1.9.md](release-notes-v1.9.md) — v1.9 real-world validation: `space-invaders` port on v2d, getting-started guide, SDL2→v2d recipe
- [release-notes-v2.0.md](release-notes-v2.0.md) — v2.0 native 2D effects (scanlines/vignette/CRT/desaturate/pixelate), hardware pixel verification and API freeze
- [release-notes-v2.0.1.md](release-notes-v2.0.1.md) — v2.0.1 Galaga native CRT, effect fill-cost benchmark and chained-pass verification
- [release-notes-v2.1.md](release-notes-v2.1.md) — v2.1 additive transitions, colour grading and low-res CRT benchmark
- [release-notes-v2.1.1.md](release-notes-v2.1.1.md) — v2.1.1 transitions and colour grading wired into the Galaga and Space Invaders ports
- [release-notes-v2.2.md](release-notes-v2.2.md) — v2.2 native custom 2D shaders (raylib-compatible Cg subset, SceShaccCg compile/cache, uniform ring, example/bench, Space Invaders integration)
- [plan.md](plan.md) — milestones, sprint map, verification, risks
- [hardware.md](hardware.md) — Vita hardware facts and measured costs used by the design
- [profiling-and-benchmarking.md](profiling-and-benchmarking.md) — measurement methodology, PS Vita profiling/benchmarking tool & plugin catalog, reporting template
- [lessons-learned.md](lessons-learned.md) — durable findings (`LL-NNN`) with evidence
- [recipes/README.md](recipes/README.md) — step-by-step techniques and how to verify them
- [skill/README.md](skill/README.md) — draft of the reusable `psvitadeveloper` skill
- [sprints/README.md](sprints/README.md) — sprint cadence and index (S00–S25 done; S26–S29 planned for raylib 6.5-dev 3D/parity)

Status: v2.2.0 released (Sprints 00–25 done, hardware-verified). S26–S29 are
planned (2026-12-28): GXM 3D pipeline/camera/primitives → meshes/materials/3D
collision → models/model loaders/skeletal animation → automation/VR/`PSP_*` full
raylib 6.5-dev parity (630/630 functions, 56/56 types), targeting v2.6.0.
