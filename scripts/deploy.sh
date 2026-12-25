#!/usr/bin/env bash
# Build and deploy a v2d example VPK to a PS Vita running VitaCompanion.
#
#   ./scripts/deploy.sh install    first install: stage under ux0:/data, promote, launch
#   ./scripts/deploy.sh            fast loop: quit, upload eboot.bin, launch, fetch log
#   ./scripts/deploy.sh --no-build skip building
#   ./scripts/deploy.sh --verify   quit the app after launch and require "Quit."
#   ./scripts/deploy.sh --vpk PATH use a specific VPK (or set VPK=...)
#   ./scripts/deploy.sh --log-wait=N seconds to wait before fetching the log (default 13)
#
# Environment defaults match the workspace console:
#   VITA_IP=192.168.0.109 VITA_IFACE=wlo1 VITA_SRC_IP=192.168.0.139
#   VITA_CMD_PORT=1338    VITA_FTP_PORT=1337
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
VITA_IP=${VITA_IP:-192.168.0.109}
VITA_IFACE=${VITA_IFACE:-wlo1}
VITA_SRC_IP=${VITA_SRC_IP:-192.168.0.139}
VITA_CMD_PORT=${VITA_CMD_PORT:-1338}
VITA_FTP_PORT=${VITA_FTP_PORT:-1337}
BUILD_DIR=${BUILD_DIR:-$ROOT/build/vita}
MODE=loop
VERIFY=0
DO_BUILD=1
LOG_WAIT=${LOG_WAIT:-13}
VPK_OVERRIDE=${VPK:-}
while [ "$#" -gt 0 ]; do
    arg=$1
    case "$arg" in
        install) MODE=install ;;
        --no-build) DO_BUILD=0 ;;
        --verify) VERIFY=1 ;;
        --log-wait=*) LOG_WAIT=${arg#*=} ;;
        --log-wait) shift; LOG_WAIT=${1:?missing value for --log-wait} ;;
        --vpk) shift; VPK_OVERRIDE=${1:?missing value for --vpk} ;;
        --vpk=*) VPK_OVERRIDE=${arg#*=} ;;
        -h|--help) sed -n '2,16p' "$0"; exit 0 ;;
        *) echo "unknown argument: $arg (try --help)" >&2; exit 2 ;;
    esac
    shift
done

vita_cmd() {
    local long=${2:-short}
    if [ "$long" = long ]; then
        printf '%s\n' "$1" | timeout 180 nc -s "$VITA_SRC_IP" -q 30 -w 170 "$VITA_IP" "$VITA_CMD_PORT"
    else
        printf '%s\n' "$1" | timeout 60 nc -s "$VITA_SRC_IP" -q 8 -w 25 "$VITA_IP" "$VITA_CMD_PORT"
    fi
}
ftp_url() { printf 'ftp://%s:%s/%s' "$VITA_IP" "$VITA_FTP_PORT" "$1"; }
vita_put() {
    local attempt
    for attempt in 1 2 3; do
        if curl -sS --interface "$VITA_IFACE" --max-time 180 --connect-timeout 15 \
             --ftp-create-dirs -T "$1" "$(ftp_url "$2")"; then
            return 0
        fi
        sleep 2
    done
    return 1
}
vita_get() { curl -sS --interface "$VITA_IFACE" --max-time 30 "$(ftp_url "$1")"; }
crash_dumps() { vita_get "ux0:/data/" | grep -c 'psp2core' || true; }

preflight() {
    for port in "$VITA_FTP_PORT" "$VITA_CMD_PORT"; do
        if ! timeout 5 nc -s "$VITA_SRC_IP" -z -w 4 "$VITA_IP" "$port" 2>/dev/null; then
            echo "error: port $port at $VITA_IP is not answering (console asleep or Wi-Fi down?)" >&2
            exit 1
        fi
    done
}

if [ "$DO_BUILD" = 1 ]; then
    echo "== build =="
    cmake --preset vita >/dev/null
    cmake --build --preset vita
fi

if [ -n "$VPK_OVERRIDE" ]; then
    VPK=$VPK_OVERRIDE
    [ -f "$VPK" ] || { echo "error: VPK not found: $VPK" >&2; exit 1; }
else
    mapfile -t _vpks < <(find "$BUILD_DIR" -name '*.vpk' | sort)
    if [ "${#_vpks[@]}" -eq 0 ]; then echo "error: no VPK in $BUILD_DIR" >&2; exit 1; fi
    if [ "${#_vpks[@]}" -gt 1 ]; then
        echo "error: several VPKs found; choose one with --vpk PATH or VPK=..." >&2
        printf '  %s\n' "${_vpks[@]}" >&2
        exit 1
    fi
    VPK=${_vpks[0]}
fi
TID=$(grep -E '^VITA_TITLEID:' "$BUILD_DIR/CMakeCache.txt" 2>/dev/null | cut -d= -f2- || true)
TID=${TID:-VITD00001}

preflight
echo "== target $VITA_IP  title $TID  vpk $VPK =="
BEFORE=$(crash_dumps)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
unzip -q "$VPK" -d "$WORK/app"

if [ "$MODE" = install ]; then
    echo "== stage + promote =="
    ( cd "$WORK/app" && find . -type f | sed 's|^\./||' | while read -r f; do
        vita_put "$WORK/app/$f" "ux0:/data/stage_$TID/$f"
    done )
    out=$(vita_cmd "promote ux0:/data/stage_$TID" long)
    echo "$out"
    case "$out" in *Promoted*) ;; *) echo "promote failed" >&2; exit 1 ;; esac
else
    vita_cmd "quit $TID" || true
    sleep 4
    echo "== upload eboot.bin =="
    vita_put "$WORK/app/eboot.bin" "ux0:/app/$TID/eboot.bin"
    remote_sum=$(vita_get "ux0:/app/$TID/eboot.bin" | sha256sum | cut -d' ' -f1)
    local_sum=$(sha256sum "$WORK/app/eboot.bin" | cut -d' ' -f1)
    [ "$remote_sum" = "$local_sum" ] || { echo "eboot.bin mismatch on device" >&2; exit 1; }
    echo "eboot.bin verified on device"
fi

echo "== launch =="
out=$(vita_cmd "launch $TID")
echo "$out"
case "$out" in *Launched*) ;; *) echo "launch failed" >&2; exit 1 ;; esac

if [ "$VERIFY" = 1 ]; then
    sleep 2
    out=$(vita_cmd "quit $TID")
    case "$out" in *Quit*) echo "verified: $TID was running" ;; *) echo "not running" >&2; exit 1 ;; esac
fi

if [ "$LOG_WAIT" != "0" ]; then
    echo "== waiting ${LOG_WAIT}s for the app to finish, then fetching log =="
    sleep "$LOG_WAIT"
    echo "== log: ux0:/data/$TID/log.txt =="
    vita_get "ux0:/data/$TID/log.txt" || true
fi

AFTER=$(crash_dumps)
if [ "$AFTER" -gt "$BEFORE" ]; then
    echo "CRASH: new core dump on the console" >&2
    exit 1
fi
echo "== done =="
