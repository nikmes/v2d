#!/usr/bin/env bash
# Build profiling variants of the v2d bench suite in a separate build tree.
#
#   ./scripts/profile_build.sh                 # build/vita-prof with V2D_PROFILING=ON (HUD bench VPKs)
#   ./scripts/profile_build.sh --gprof         # build/vita-gprof with vitagprof (-pg, non-ASLR)
#   ./scripts/profile_build.sh --gprof-report  # fetch gmon.out and run arm-vita-eabi-gprof
#   ./scripts/profile_build.sh --link-libc-p   # allow creating libc_p.a -> libc.a in the SDK
#   ./scripts/profile_build.sh --build-dir DIR  # override the prof build directory
#
# The default release tree build/vita is never modified. Optional vitagprof requires
# libvitagprof.a + vitagprof.h installed in $VITASDK (Aztorius/vita-gprof); no Sony
# modules or third-party binaries are downloaded or redistributed by this script.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
VITASDK=${VITASDK:-/home/psvita/vitasdk}
VITA_IP=${VITA_IP:-192.168.0.109}
VITA_IFACE=${VITA_IFACE:-wlo1}
VITA_FTP_PORT=${VITA_FTP_PORT:-1337}
VITA_TITLE_ID=${VITA_TITLE_ID:-VITD00001}
GPROF=0
REPORT=0
LINK_LIBC_P=0
BUILD_DIR=

usage() { sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; }

while [ "$#" -gt 0 ]; do
    case "$1" in
        --gprof) GPROF=1 ;;
        --gprof-report) REPORT=1 ;;
        --link-libc-p) LINK_LIBC_P=1 ;;
        --build-dir) shift; BUILD_DIR=${1:?missing dir} ;;
        --build-dir=*) BUILD_DIR=${1#*=} ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown argument: $1 (try --help)" >&2; exit 2 ;;
    esac
    shift
done

if [ "$REPORT" = 1 ]; then
    GD=$ROOT/build/vita-gprof
    OUT_GMON=${GPROF_OUT:-$GD/gmon.out}
    ELF=
    for cand in "$GD/examples/bench_suite/v2d_bench_prof333" \
                "$GD/examples/bench_suite/v2d_bench_prof333.velf"; do
        if [ -f "$cand" ]; then ELF=$cand; break; fi
    done
    if [ -z "$ELF" ]; then
        echo "error: no vitagprof ELF found in $GD (run --gprof first)" >&2; exit 1
    fi
    mkdir -p "$GD"
    echo "== fetching ux0:/data/$VITA_TITLE_ID/gmon.out =="
    curl -sS --interface "$VITA_IFACE" --max-time 60 \
        "ftp://$VITA_IP:${VITA_FTP_PORT}/ux0:/data/$VITA_TITLE_ID/gmon.out" -o "$OUT_GMON"
    GPROF_BIN="$VITASDK/bin/arm-vita-eabi-gprof"
    [ -x "$GPROF_BIN" ] || GPROF_BIN=$(command -v arm-vita-eabi-gprof || true)
    [ -n "$GPROF_BIN" ] || { echo "error: arm-vita-eabi-gprof not found" >&2; exit 1; }
    "$GPROF_BIN" "$ELF" "$OUT_GMON" > "$GD/gprof.txt"
    echo "== gprof report saved to $GD/gprof.txt (ELF $ELF) =="
    head -40 "$GD/gprof.txt"
    exit 0
fi

if [ "$GPROF" = 1 ]; then
    BUILD_DIR=${BUILD_DIR:-$ROOT/build/vita-gprof}
    HDR="$VITASDK/arm-vita-eabi/include/vitagprof.h"
    LIB="$VITASDK/arm-vita-eabi/lib/libvitagprof.a"
    if [ ! -f "$HDR" ] || [ ! -f "$LIB" ]; then
        echo "error: vitagprof not installed in $VITASDK" >&2
        cat >&2 <<'MSG'
Build and install Aztorius/vita-gprof into VITASDK first:
  git clone https://github.com/Aztorius/vita-gprof /tmp/vita-gprof
  cmake -S /tmp/vita-gprof -B /tmp/vita-gprof/build && cmake --build /tmp/vita-gprof/build
  cmake --install /tmp/vita-gprof/build
Then rerun with --gprof (and --link-libc-p if libc_p.a is missing).
MSG
        exit 1
    fi
    LIBC="$VITASDK/arm-vita-eabi/lib/libc.a"
    LIBCP="$VITASDK/arm-vita-eabi/lib/libc_p.a"
    if [ ! -e "$LIBCP" ]; then
        if [ "$LINK_LIBC_P" = 1 ]; then
            ln -s "$LIBC" "$LIBCP"
            echo "created $LIBCP -> $LIBC"
        else
            echo "error: $LIBCP missing (needed by -pg); rerun with --link-libc-p to create symlink" >&2
            exit 1
        fi
    fi
    echo "== configure $BUILD_DIR (V2D_PROFILING=ON V2D_VITAGPROF=ON) =="
    cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
        -DCMAKE_BUILD_TYPE=Release -DV2D_BUILD_EXAMPLES=ON -DV2D_BUILD_TESTS=OFF \
        -DV2D_PROFILING=ON -DV2D_VITAGPROF=ON >/dev/null
    cmake --build "$BUILD_DIR" --target examples/bench_suite/v2d_bench_prof333.vpk examples/bench_suite/v2d_bench_prof.vpk \
        -j"$(nproc)"
    echo "== vitagprof bench VPKs =="
    ls -l "$BUILD_DIR/examples/bench_suite"/*.vpk
    echo "run one, then: $0 --gprof-report"
    exit 0
fi

BUILD_DIR=${BUILD_DIR:-$ROOT/build/vita-prof}
echo "== configure $BUILD_DIR (V2D_PROFILING=ON) =="
cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DV2D_BUILD_EXAMPLES=ON -DV2D_BUILD_TESTS=OFF \
    -DV2D_PROFILING=ON -DV2D_VITAGPROF=OFF >/dev/null
cmake --build "$BUILD_DIR" --target examples/bench_suite/v2d_bench_prof333.vpk examples/bench_suite/v2d_bench_prof.vpk \
    -j"$(nproc)"
echo "== profiling bench VPKs =="
ls -l "$BUILD_DIR/examples/bench_suite"/*.vpk
