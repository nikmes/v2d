# Skill draft — `psvitadeveloper`

This directory is the canonical source for the standalone `psvitadeveloper` skill, built
from v2d's development (Sprints 00–12). It is self-contained: `SKILL.md` plus
`references/*.md`, no repo-relative links.

## Structure

- [`psvitadeveloper/SKILL.md`](psvitadeveloper/SKILL.md) — frontmatter (`name`,
  `description`) and the core workflow/lessons with source tags.
- `psvitadeveloper/references/` — self-contained checklists:
  `hardware.md`, `toolchain-and-deploy.md`, `gxm-renderer.md`, `audio-and-input.md`,
  `raylib-compat-and-testing.md`, `release-and-publish.md`.

## Promotion / install

```sh
bash scripts/install_skill.sh
```

The script validates the frontmatter, rejects repo-relative links/`..`/`TODO`, ensures
`SKILL.md` references every file in `references/`, copies the directory to
`~/.kimi-code/skills/psvitadeveloper/` and diffs the repo copy against the installed copy.
Skill loading happens at session start from `~/.kimi-code/skills/`; after installing,
start a new session to confirm the skill appears (repo and installed copies match).

## What belongs in the skill

Generic, reusable PS Vita development knowledge — not v2d internals:

- environment/toolchain checks and the build → deploy → evidence loop;
- native SceGxm workflows (device, display, frame fences, program/state cache, texture rules);
- runtime `SceShaccCg` shader compile and GXP caching;
- memory budget rules, `sceAudioOut` audio, input, file paths;
- verification discipline: host tests, no-GL checks, VPK checks, hardware-only performance
  claims, benchmark protocol, readback evidence;
- pitfalls with source tags: `[measured: device, date]`, `[public: ...]`, `[derived]`,
  `[practice]`.

## What stays in v2d

v2d-specific API, source layout, release notes and sprint plans stay in the v2d repository
(`docs/`); the skill keeps only the reusable techniques.

## Maintenance

- Every sprint: if a lesson or recipe generalizes beyond v2d, copy it into the skill draft
  with a source tag; run `scripts/install_skill.sh` to keep the installed copy in sync.
