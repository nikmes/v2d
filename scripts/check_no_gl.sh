#!/usr/bin/env bash
# Fail if the Vita artifact imports/depends on OpenGL, GLES, EGL, vitaGL or Piglet.
# Usage: scripts/check_no_gl.sh [artifact ...]
# Defaults to the Sprint 00 example ELF and libv2d.a.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
NM=${VITASDK:-/home/psvita/vitasdk}/bin/arm-vita-eabi-nm
[ -x "$NM" ] || NM=$(command -v arm-vita-eabi-nm || true)
if [ -z "$NM" ] || [ ! -x "$NM" ]; then
    echo "check_no_gl: arm-vita-eabi-nm not found" >&2
    exit 2
fi

if [ "$#" -gt 0 ]; then
    TARGETS=("$@")
else
    TARGETS=()
    for f in "$ROOT"/build/vita/examples/*/v2d_*; do
        case "$f" in
            *.self|*.velf|*.vpk|*.out|*_param.sfo) continue ;;
        esac
        [ -f "$f" ] && TARGETS+=("$f")
    done
    TARGETS+=("$ROOT/build/vita/src/libv2d.a")
fi

failed=0
for f in "${TARGETS[@]}"; do
    if [ ! -e "$f" ]; then
        echo "check_no_gl: missing $f" >&2
        exit 2
    fi
    echo "check_no_gl: scanning $f"

    syms=$("$NM" -A "$f" 2>/dev/null | awk '{print $NF}' | sort -u || true)
    bad=$(printf '%s\n' "$syms" | grep -E '^(gl[A-Z][A-Za-z0-9_]*|egl[A-Z][A-Za-z0-9_]*|vgl[A-Z][A-Za-z0-9_]*|vitaGL.*|ScePiglet.*|scePiglet.*)$' || true)
    if [ -n "$bad" ]; then
        echo "check_no_gl: FAIL: forbidden symbols in $f:" >&2
        printf '%s\n' "$bad" | sed 's/^/  /' >&2
        failed=1
    fi

    if strings "$f" 2>/dev/null | grep -qE 'vitaGL|libGLESv2|libEGL|ScePiglet|libScePiglet'; then
        echo "check_no_gl: FAIL: forbidden library/name string in $f" >&2
        strings "$f" 2>/dev/null | grep -E 'vitaGL|libGLESv2|libEGL|ScePiglet|libScePiglet' | head -5 | sed 's/^/  /' >&2
        failed=1
    fi
done

if [ "$failed" -ne 0 ]; then
    echo "check_no_gl: FAILED"
    exit 1
fi
echo "check_no_gl: OK (no GL/EGL/vitaGL/Piglet symbols)"
