# v2d documentation

v2d is a native SceGxm 2D game library for PS Vita homebrew: raylib-compatible 2D API,
fixed 2D rendering pipeline, TrueType text, software-mixed audio and console input.

- [design.md](design.md) — architecture, decisions, API surface, memory and conventions
- [api.md](api.md) — complete public API reference, quick start, compatibility and absent list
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
- [plan.md](plan.md) — milestones, sprint map, verification, risks
- [hardware.md](hardware.md) — Vita hardware facts and measured costs used by the design
- [profiling-and-benchmarking.md](profiling-and-benchmarking.md) — measurement methodology, PS Vita profiling/benchmarking tool & plugin catalog, reporting template
- [lessons-learned.md](lessons-learned.md) — durable findings (`LL-NNN`) with evidence
- [recipes/README.md](recipes/README.md) — step-by-step techniques and how to verify them
- [skill/README.md](skill/README.md) — draft of the reusable `psvitadeveloper` skill
- [sprints/README.md](sprints/README.md) — sprint cadence and index (S00–S21)

Status: v1.8.0 released (Sprints 00–19 done, hardware-verified); S20–S21 planned
(v1.9 real-world validation, v2.0 native 2D effects + API freeze).
