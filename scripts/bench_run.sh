#!/usr/bin/env bash
# Run the v2d bench_suite on a physical PS Vita for N repeats and save raw logs.
#
#   ./scripts/bench_run.sh [--variant release333|release|prof333|prof] [--vpk PATH]
#                          [--repeats N] [--log-wait SECONDS] [--out DIR]
#                          [--install] [--no-build]
#
# Defaults match the workspace console: VITA_IP=192.168.0.109, VITA_IFACE=wlo1,
# VITA_SRC_IP=192.168.0.139, VITA_CMD_PORT=1338, VITA_FTP_PORT=1337.
# Uses scripts/deploy.sh (preflight, quit, upload eboot, launch, log wait, core-dump check).
# Never sends VitaCompanion destroy/reboot.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
VITA_IP=${VITA_IP:-192.168.0.109}
VITA_IFACE=${VITA_IFACE:-wlo1}
VITA_SRC_IP=${VITA_SRC_IP:-192.168.0.139}
VITA_CMD_PORT=${VITA_CMD_PORT:-1338}
VITA_FTP_PORT=${VITA_FTP_PORT:-1337}
VARIANT=release333
VPK_OVERRIDE=
REPEATS=3
LOG_WAIT=180
OUT=
INSTALL=0
DO_BUILD=1

usage() { sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; }

while [ "$#" -gt 0 ]; do
    arg=$1
    case "$arg" in
        --variant) shift; VARIANT=${1:?missing variant} ;;
        --variant=*) VARIANT=${arg#*=} ;;
        --vpk) shift; VPK_OVERRIDE=${1:?missing vpk} ;;
        --vpk=*) VPK_OVERRIDE=${arg#*=} ;;
        --repeats) shift; REPEATS=${1:?missing repeat count} ;;
        --repeats=*) REPEATS=${arg#*=} ;;
        --log-wait) shift; LOG_WAIT=${1:?missing log wait} ;;
        --log-wait=*) LOG_WAIT=${arg#*=} ;;
        --out) shift; OUT=${1:?missing output dir} ;;
        --out=*) OUT=${arg#*=} ;;
        --install) INSTALL=1 ;;
        --no-build) DO_BUILD=0 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown argument: $arg (try --help)" >&2; exit 2 ;;
    esac
    shift
done

case "$VARIANT" in
    release)   VPK="$ROOT/build/vita/examples/bench_suite/v2d_bench.vpk"; BUILD_DIR="$ROOT/build/vita" ;;
    release333) VPK="$ROOT/build/vita/examples/bench_suite/v2d_bench333.vpk"; BUILD_DIR="$ROOT/build/vita" ;;
    prof)      VPK="$ROOT/build/vita-prof/examples/bench_suite/v2d_bench_prof.vpk"; BUILD_DIR="$ROOT/build/vita-prof" ;;
    prof333)   VPK="$ROOT/build/vita-prof/examples/bench_suite/v2d_bench_prof333.vpk"; BUILD_DIR="$ROOT/build/vita-prof" ;;
    *) echo "error: unknown --variant '$VARIANT' (use release, release333, prof, prof333)" >&2; exit 2 ;;
esac
if [ -n "$VPK_OVERRIDE" ]; then
    VPK=$VPK_OVERRIDE
fi
[ -f "$VPK" ] || { echo "error: VPK not found: $VPK" >&2; exit 1; }
case "$REPEATS" in ''|*[!0-9]*) echo "error: --repeats must be a positive integer" >&2; exit 2 ;; esac
[ "$REPEATS" -ge 1 ] || { echo "error: --repeats must be >= 1" >&2; exit 2; }
if [ -z "$OUT" ]; then
    OUT="/tmp/v2d-bench/$(date -u +%Y%m%dT%H%M%SZ)"
fi
mkdir -p "$OUT"

if [ "$DO_BUILD" = 1 ]; then
    echo "== build ($VARIANT) =="
    export VITASDK=${VITASDK:-/home/psvita/vitasdk}
    case "$VARIANT" in
        release|release333)
            cmake --preset vita >/dev/null
            cmake --build --preset vita --target \
                examples/bench_suite/v2d_bench.vpk examples/bench_suite/v2d_bench333.vpk \
                -j"$(nproc)"
            ;;
        prof|prof333)
            "$ROOT/scripts/profile_build.sh"
            ;;
    esac
fi

TID=$(grep -E '^VITA_TITLEID:' "$BUILD_DIR/CMakeCache.txt" 2>/dev/null | cut -d= -f2- || true)
TID=${TID:-VITD00001}
VPK_SHA=$(sha256sum "$VPK" | cut -d' ' -f1)
cat > "$OUT/meta.txt" <<META
variant=$VARIANT
vpk=$VPK
vpk_sha256=$VPK_SHA
title_id=$TID
repeats=$REPEATS
log_wait=$LOG_WAIT
date_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)
device=$VITA_IP
META

echo "== bench_run: variant=$VARIANT title=$TID repeats=$REPEATS out=$OUT =="
for i in $(seq 1 "$REPEATS"); do
    echo "== run $i/$REPEATS =="
    if [ "$INSTALL" = 1 ]; then
        BUILD_DIR="$BUILD_DIR" "$ROOT/scripts/deploy.sh" --no-build --vpk "$VPK" \
            --log-wait 0 install > "$OUT/run-$i.deploy.txt" 2>&1 || {
            echo "error: deploy install failed (see $OUT/run-$i.deploy.txt)" >&2; exit 1; }
        INSTALL=0
    fi
    # Record the previous log so polling can tell the new run's log apart.
    OLD_HASH=""
    if curl -sS --interface "$VITA_IFACE" --max-time 20 \
        "ftp://$VITA_IP:${VITA_FTP_PORT}/ux0:/data/$TID/log.txt" -o "$OUT/run-$i.prev.log" 2>/dev/null; then
        OLD_HASH=$(sha256sum "$OUT/run-$i.prev.log" | cut -d' ' -f1)
    fi
    BUILD_DIR="$BUILD_DIR" "$ROOT/scripts/deploy.sh" --no-build --vpk "$VPK" \
        --log-wait 0 > "$OUT/run-$i.deploy.txt" 2>&1 || {
        echo "error: deploy/launch $i failed (see $OUT/run-$i.deploy.txt)" >&2; exit 1; }
    # Poll the device log until the app has exited cleanly (or LOG_WAIT expires).
    WAITED=0
    DONE=0
    while [ "$WAITED" -lt "$LOG_WAIT" ]; do
        sleep 5
        WAITED=$((WAITED + 5))
        if curl -sS --interface "$VITA_IFACE" --max-time 20 \
            "ftp://$VITA_IP:${VITA_FTP_PORT}/ux0:/data/$TID/log.txt" -o "$OUT/run-$i.tmp" 2>/dev/null; then
            NEW_HASH=$(sha256sum "$OUT/run-$i.tmp" | cut -d' ' -f1)
            if [ -n "$NEW_HASH" ] && [ "$NEW_HASH" != "$OLD_HASH" ] && \
               grep -q "shutdown: complete" "$OUT/run-$i.tmp"; then
                mv "$OUT/run-$i.tmp" "$OUT/run-$i.log"
                DONE=1
                break
            fi
        fi
    done
    rm -f "$OUT/run-$i.tmp" "$OUT/run-$i.prev.log"
    if [ "$DONE" != 1 ]; then
        echo "error: run $i did not finish within ${LOG_WAIT}s (log not saved)" >&2
        exit 1
    fi
    echo "saved $OUT/run-$i.log ($(wc -c < "$OUT/run-$i.log") bytes, ${WAITED}s)"
done
echo "== done: logs in $OUT =="
echo "report: python3 tools/bench_report.py $OUT/run-*.log"
