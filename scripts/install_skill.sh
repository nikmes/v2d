#!/usr/bin/env bash
# Validate and install the standalone psvitadeveloper skill into ~/.kimi-code/skills/.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/docs/skill/psvitadeveloper"
DEST="${PSVITA_SKILL_DIR:-$HOME/.kimi-code/skills/psvitadeveloper}"

python3 - "$SRC" <<'PY'
import os, re, sys
src = sys.argv[1]
skill = os.path.join(src, 'SKILL.md')
if not os.path.isfile(skill):
    sys.exit('error: missing SKILL.md')
text = open(skill).read()
if not text.startswith('---\n'):
    sys.exit('error: SKILL.md missing YAML frontmatter')
fm_end = text.find('\n---\n', 4)
if fm_end < 0:
    sys.exit('error: SKILL.md frontmatter not closed')
fm = text[4:fm_end]
if not re.search(r'^name:\s*psvitadeveloper\s*$', fm, re.M):
    sys.exit('error: frontmatter name must be psvitadeveloper')
if not re.search(r'^description:\s*\S', fm, re.M):
    sys.exit('error: frontmatter description missing')
for base, _, files in os.walk(src):
    for f in files:
        p = os.path.join(base, f)
        if not f.endswith('.md'):
            continue
        t = open(p, errors='ignore').read()
        if re.search(r'\]\((?:\.\./|/|docs/|examples/|src/)', t) or re.search(r'`(?:docs|examples|src)/', t):
            sys.exit(f'error: repo-relative link/path in {os.path.relpath(p, src)}')
        if 'TODO' in t:
            sys.exit(f'error: TODO left in {os.path.relpath(p, src)}')
refs = sorted(f for f in os.listdir(os.path.join(src, 'references')) if f.endswith('.md')) if os.path.isdir(os.path.join(src, 'references')) else []
if not refs:
    sys.exit('error: references/ missing or empty')
for r in refs:
    if f'references/{r}' not in text:
        sys.exit(f'error: SKILL.md does not reference references/{r}')
print(f'install_skill: validation OK ({len(refs)} references)')
PY

mkdir -p "$DEST"
rm -rf "$DEST"/*
cp -r "$SRC"/. "$DEST"/
diff -r "$SRC" "$DEST"
echo "install_skill: installed to $DEST (repo and installed copies match)"
