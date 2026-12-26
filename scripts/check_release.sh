#!/usr/bin/env bash
# S11 release gate: host tests, no-GL guard, API docs completeness, VPK checks and
# frame-path invariants (no sceGxmFinish outside shutdown, no GL symbols).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

echo "== host tests =="
cmake --preset host >/dev/null
cmake --build --preset host >/dev/null
ctest --preset host --output-on-failure

echo "== no-GL guard =="
bash scripts/check_no_gl.sh

echo "== API docs completeness =="
python3 tools/check_api_docs.py

echo "== bench report self-test =="
python3 tools/bench_report.py --self-test

echo "== compatibility ledger =="
python3 tools/gen_compat_ledger.py --check

echo "== VPK checks =="
shopt -s nullglob
vpks=(build/vita/examples/*/*.vpk)
if [ "${#vpks[@]}" -eq 0 ]; then
    echo "error: no example VPKs found; run cmake --preset vita && cmake --build --preset vita" >&2
    exit 1
fi
for vpk in "${vpks[@]}"; do
    out=$(python3 scripts/check_vpk.py "$vpk" 2>&1 | tail -1)
    case "$out" in
        *"0 error(s), 0 warning(s)"*) ;;
        *) echo "check_vpk failed for $vpk: $out" >&2; exit 1 ;;
    esac
done
echo "check_vpk: ${#vpks[@]} VPK(s) OK"

echo "== frame-path invariants =="
python3 - <<'PY'
import sys
p = 'src/platform/vita/v2d_vita_gxm.c'
src = open(p).read().splitlines()
hits = [(i + 1, l.strip()) for i, l in enumerate(src) if 'sceGxmFinish' in l]
if len(hits) != 1:
    print('error: expected exactly one sceGxmFinish reference (shutdown), got', hits, file=sys.stderr)
    sys.exit(1)
# verify it is inside v2d__gxm_shutdown (simple brace scan from function start)
start = next(i for i, l in enumerate(src) if l.startswith('void v2d__gxm_shutdown('))
depth = 0
end = start
seen = False
for i in range(start, len(src)):
    depth += src[i].count('{') - src[i].count('}')
    if '{' in src[i]:
        seen = True
    if seen and depth == 0:
        end = i
        break
line_no = hits[0][0] - 1
if not (start <= line_no <= end):
    print('error: sceGxmFinish referenced outside v2d__gxm_shutdown:', hits, file=sys.stderr)
    sys.exit(1)
print('frame-path: sceGxmFinish only in v2d__gxm_shutdown (line %d)' % hits[0][0])
PY

echo "check_release: OK"
