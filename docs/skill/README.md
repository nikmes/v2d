# Skill draft — `psvitadeveloper`

This directory is the seed for a reusable agent skill, `psvitadeveloper`, built from v2d's
development. It stays in the repo while v2d is developed, then is promoted to
`~/.kimi-code/skills/psvitadeveloper/` at release (S11-T6).

## What belongs in the skill

Generic, reusable PS Vita development knowledge — not v2d internals:

- environment/toolchain checks and the build → deploy → evidence loop;
- native SceGxm workflows (device, display, frame fences, depth surface requirement,
  program/state cache, texture rules);
- runtime `SceShaccCg` shader compile and GXP caching (and when offline `psp2cgc` is used);
- memory budget rules, `sceAudioOut` audio, input, file paths;
- verification discipline: host tests, no-GL checks, VPK checks, hardware-only
  performance claims, framebuffer/readback evidence;
- pitfalls with source tags: `[measured: device, date]`, `[public: ...]`, `[derived]`,
  `[practice]`.

## What stays in v2d

v2d-specific API, source layout and sprint plans stay in `docs/design.md`,
`docs/plan.md` and `docs/sprints/`. The skill links to the techniques, not the code.

## Maintenance

- Every sprint: if a lesson or recipe generalizes beyond v2d, copy it into the skill draft
  with a source tag.
- `docs/lessons-learned.md` and `docs/recipes/` are the raw material; the skill is the
  curated, self-contained version.
- Promotion (S11-T6): make `references/` self-contained, remove repo-relative links, and
  install to `~/.kimi-code/skills/psvitadeveloper/`.

## Files

- [`psvitadeveloper/SKILL.md`](psvitadeveloper/SKILL.md) — draft skill body
