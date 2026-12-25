# Recipe — build, deploy to a physical Vita and collect evidence

**When:** any sprint with a visible or audible feature; hardware evidence is required.

**Prerequisites:** VitaSDK in `$VITASDK`; console running VitaCompanion (FTP 1337,
command 1338) reachable from the host; `ssh`/`nc`/`curl` available; the host interface
matches the console network (`VITA_IFACE`, default `wlo1`).

## Steps

1. **Build the VPK** with the Vita preset:
   `cmake --preset vita && cmake --build --preset vita`.
   Example artifact: `build/vita/examples/hello_clear/v2d_hello.vpk`.
2. **Static checks before touching the console:**
   `python3 scripts/check_vpk.py <vpk>` (0 errors) and `./scripts/check_no_gl.sh`.
3. **First install (stage + promote):** `./scripts/deploy.sh install`. It unzips the
   VPK, uploads to `ux0:/data/stage_<TITLEID>`, sends `promote` to move it into
   `ux0:/app/<TITLEID>`, launches, waits, fetches the log and checks for a new core dump.
4. **Fast loop after the first install:** `./scripts/deploy.sh --no-build` — quits the
   app, uploads `eboot.bin`, verifies its SHA-256 on device, launches, fetches the log.
5. **Read the evidence:** the app writes `ux0:data/VITD00001/log.txt`; the deploy script
   prints it. Include device model, firmware, clocks and the build id line
   (`build: v2d <ver> (<id>)`) in the sprint notes.
6. **Crash dumps:** the script compares the count of `ux0:/data/psp2core-*` before and
   after the run (LL-006). On a new dump, download it from FTP and report it.

## Verify

- The log contains `InitWindow: ready`, the expected feature lines, and a clean end
  (`shutdown: complete`).
- For pixel evidence, log a framebuffer checksum after `sceGxmFinish` +
  `sceKernelSyncVMDomain` (see LL-005); e.g. S00: `pixel0=0xFFA06020`.
- `== done ==` in the deploy output with no `CRASH:` line.
- Timing lines (e.g. `frame 60: 16.6 ms (60.0 fps)`) show the pacing.

## Pitfalls

- Port 1338/1337 unreachable: the console is asleep or on another network segment; the
  script preflights both ports and fails fast.
- `promote` moves the staging directory; never stage inside `ux0:/app/`.
- An app directory is read-only while the app runs; quit before uploading `eboot.bin`.
- Old core dumps stay on the card; compare counts, do not test for presence.

## Code

`scripts/deploy.sh`, `src/platform/vita/v2d_vita_log.c`.

## Diagnosing pixel failures

When a hardware probe disagrees with the expectation, add a temporary coarse dump of
the front display buffer (e.g. rows every 60 px, or a column every 20 px, reading
`U32` words as `A8B8G8R8`) after `sceGxmFinish` + `sceKernelSyncVMDomain`, deploy once,
then remove the dump. This shows the actual shape/boundary (e.g. an uncovered wedge from
a bad quad index pattern) instead of guessing from four fixed probes (LL-021).

## Examples with assets

The fast loop uploads only `eboot.bin`; an example whose VPK contains `assets/` (packed
with `v2d_add_vpk(... APP_FILES ...)`) needs `./scripts/deploy.sh install` once so all
files are staged into `app0:`. Symptom if missed: `IMAGE: Failed to read file:
app0:assets/...` in the log (LL-028).
