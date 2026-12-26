#!/usr/bin/env bash
# Read-only detection of host/console profiling & benchmarking tools for v2d/raylib builds.
#
#   ./scripts/vita_tools_check.sh [--host-only]
#
# Prints a status table and setup hints. It never edits ur0:/tai/config.txt, downloads or
# installs third-party plugins/binaries, or reboots the console. Optional external HUD
# plugins (ViBeS GPL-3.0, Framecounter) are user-managed; the built-in
# v2d_prof_draw_hud overlay is the default for fw 3.70 profiling builds.
set -uo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
VITA_IP=${VITA_IP:-192.168.0.109}
VITA_SRC_IP=${VITA_SRC_IP:-192.168.0.139}
VITA_IFACE=${VITA_IFACE:-wlo1}
VITA_FTP_PORT=${VITA_FTP_PORT:-1337}
VITA_CMD_PORT=${VITA_CMD_PORT:-1338}
HOST_ONLY=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        --host-only) HOST_ONLY=1 ;;
        -h|--help) sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown argument: $1 (try --help)" >&2; exit 2 ;;
    esac
    shift
done

FAIL=0
ok()   { printf '  [ok]      %-24s %s\n' "$1" "${2:-}"; }
opt()  { printf '  [optional]%-24s %s\n' "$1" "${2:-}"; }
miss() { printf '  [missing] %-24s %s\n' "$1" "${2:-}"; }

echo "== Host tools =="
if [ -n "${VITASDK:-}" ] && [ -d "$VITASDK" ]; then
    ok "VITASDK" "$VITASDK"
else
    if [ -d /home/psvita/vitasdk ]; then
        ok "VITASDK (default path)" "/home/psvita/vitasdk (set VITASDK for builds)"
        VITASDK=/home/psvita/vitasdk
    else
        miss "VITASDK" "required for Vita builds"
        FAIL=1
    fi
fi
if command -v python3 >/dev/null 2>&1; then
    if python3 "$ROOT/tools/bench_report.py" --self-test >/dev/null 2>&1; then
        ok "python3 + bench_report" "self-test passes"
    else
        miss "bench_report.py" "self-test failed"
        FAIL=1
    fi
else
    miss "python3" "required for bench_report.py/config parsing"
    FAIL=1
fi
if [ -x "${VITASDK:-/home/psvita/vitasdk}/bin/arm-vita-eabi-gprof" ] || command -v arm-vita-eabi-gprof >/dev/null 2>&1; then
    ok "arm-vita-eabi-gprof" "available for vitagprof reports"
else
    opt "arm-vita-eabi-gprof" "not found in VITASDK/PATH"
fi
if [ -f "${VITASDK:-/home/psvita/vitasdk}/arm-vita-eabi/include/vitagprof.h" ] && \
   [ -f "${VITASDK:-/home/psvita/vitasdk}/arm-vita-eabi/lib/libvitagprof.a" ]; then
    ok "vitagprof" "installed in VITASDK (use profile_build.sh --gprof)"
else
    opt "vitagprof" "not installed; build Aztorius/vita-gprof for -pg profiles"
fi
if command -v ffmpeg >/dev/null 2>&1; then
    if [ -e /dev/video0 ]; then
        ok "ffmpeg + /dev/video0" "udcd_uvc capture ready (visual only, not timing)"
    else
        opt "ffmpeg" "installed; /dev/video0 absent (connect USB / load udcd_uvc plugin)"
    fi
else
    opt "ffmpeg" "not installed; needed for udcd_uvc capture"
fi
FOUND_PSP2TOOLING=0
for cmd in psp2-tooling vita_prof.py psp2prof.py; do
    if command -v "$cmd" >/dev/null 2>&1; then FOUND_PSP2TOOLING=1; fi
done
if [ "$FOUND_PSP2TOOLING" = 1 ] || [ -n "${PSP2_TOOLING_DIR:-}" ]; then
    opt "psp2-tooling" "found; requires fw 3.65 DevKit/retail-cp + user-supplied Sony os0:kd modules"
else
    opt "psp2-tooling" "not found; fw 3.65 only (CPU/GPU profiles, breakpoints, core dumps)"
fi
if command -v vita-agent-use >/dev/null 2>&1 || command -v vita_agent_use >/dev/null 2>&1; then
    opt "vita-agent-use" "found; requires a 3.65 console"
else
    opt "vita-agent-use" "not found; fw 3.65 only (agent screenshots/input/metrics)"
fi
opt "ViBeS/Framecounter" "optional external HUD plugins; manual install/reboot, not redistributed"
opt "PSVbench" "optional hardware microbenchmarks (Dhrystone/Linpack/memory/storage)"

if [ "$HOST_ONLY" = 0 ]; then
    echo "== Console tools (read-only, $VITA_IP) =="
    REACHABLE=1
    for port in "$VITA_FTP_PORT" "$VITA_CMD_PORT"; do
        if ! timeout 5 nc -s "$VITA_SRC_IP" -z -w 4 "$VITA_IP" "$port" 2>/dev/null; then
            miss "port $port" "unreachable (console asleep or Wi-Fi down)"
            REACHABLE=0
        fi
    done
    if [ "$REACHABLE" = 0 ]; then
        FAIL=1
        echo "  hint: wake the console / check VITA_IP and network; do not reboot from scripts"
    else
        ok "VitaCompanion/psp2shell ports" "1337/1338 reachable"
        CFG=""
        for cand in "ur0:/tai/config.txt" "ux0:/tai/config.txt"; do
            CFG=$(curl -sS --interface "$VITA_IFACE" --max-time 15 \
                  "ftp://$VITA_IP:${VITA_FTP_PORT}/$cand" 2>/dev/null || true)
            if [ -n "$CFG" ]; then break; fi
        done
        if [ -z "$CFG" ]; then
            opt "tai config" "could not read ur0:/tai/config.txt or ux0:/tai/config.txt over FTP"
        else
            for entry in vitacompanion psp2shell udcd_uvc net_logging_mgr; do
                if printf '%s\n' "$CFG" | grep -qi "$entry"; then
                    ok "plugin/$entry" "listed in tai config"
                else
                    opt "plugin/$entry" "not listed"
                fi
            done
            HUD_FOUND=0
            for entry in vibes framecounter; do
                if printf '%s\n' "$CFG" | grep -qi "$entry"; then
                    ok "HUD plugin/$entry" "listed in tai config (Grade D HUD; avoid FPS overlay probes)"
                    HUD_FOUND=1
                fi
            done
            if printf '%s\n' "$CFG" | grep -qiE '(^|[/_.-])fps[._-]?|fps\.suprx'; then
                opt "HUD plugin/fps?" "config mentions an FPS plugin; verify overlay region (5..88,5..24)"
                HUD_FOUND=1
            fi
            if [ "$HUD_FOUND" = 0 ]; then
                opt "external HUD" "no ViBeS/Framecounter/FPS plugin listed; use built-in v2d_prof_draw_hud"
            fi
        fi
        cat <<'HINT'
  Built-in (no config edit/reboot):
    scripts/profile_build.sh                 # build/vita-prof (V2D_PROFILING=ON + HUD bench VPKs)
    scripts/bench_run.sh --variant prof333 --repeats 3
  Optional external HUD plugins (user-managed, manual install + reboot):
    ViBeS (GPL-3.0, github.com/Rinnegatamante/ViBeS): copy ViBeS.suprx to ux0:tai/ur0:tai,
      add "*ALL" or title section in tai config, reboot; START+LEFT modes, START+RIGHT reset.
    Framecounter (github.com/Rinnegatamante/Framecounter; no licence file — verify before
      redistributing): same manual plugin setup; simple FPS counter.
    The console FPS overlay adds draw load and occupies (5..88,5..24) in readbacks.
  fw 3.65-only tools:
    psp2-tooling: Linux host, 3.65 DevKit/retail-cp + user-supplied Sony os0:kd modules
      (CPU/GPU Razor profiles, breakpoints, core dumps); never redistribute Sony modules.
    vita-agent-use: 3.65 console + physical pairing (screenshots/input/metrics JSON).
HINT
    fi
fi

if [ "$FAIL" = 0 ]; then
    echo "vita_tools_check: OK (read-only; no console config was modified)"
    exit 0
fi
echo "vita_tools_check: required tools/console unavailable" >&2
exit 1
