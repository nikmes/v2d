# Toolchain, build and deploy (PS Vita)

## Environment

- VitaSDK (`VITASDK`, e.g. `/home/psvita/vitasdk`) with `arm-vita-eabi-gcc`,
  `vita-elf-create`, `vita-make-fself`, `vita-pack-vpk`, `$VITASDK/share/vita.cmake` and
  `vita.toolchain.cmake`; `cmake` >= 3.20 and `ninja` (or Make); `python3`.
- Confirm a console deploy path: VitaCompanion FTP (1337) + command (1338), console awake
  on the same network segment; interface/source IP may need explicit settings.
- The app needs the user's own `libshacccg.suprx` at
  `ur0:data/external/libshacccg.suprx` or `ur0:data/libshacccg.suprx` (never bundle it).

## CMake for native SceGxm apps

- Toolchain: `-DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake`.
- Compile: `-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -O2 -g
  -ffunction-sections -fdata-sections -fsigned-char`; link `-Wl,--gc-sections`.
- Reserve SCE metadata headroom with `-Wl,--defsym=__sce_headroom=0x1000` once text grows
  past the first 64 KiB page (otherwise `vita-elf-create` reports segment overlap).
- Include `$VITASDK/share/vita.cmake` for `vita_create_self`/`vita_create_vpk`; call
  `vita_create_self(target.self target)` then `vita_create_vpk(target.vpk TITLEID target.self
  VERSION ... NAME ... FILE icon0.png sce_sys/icon0.png FILE ...)`. LiveArea needs
  `sce_sys/icon0.png`, `sce_sys/livearea/contents/{bg.png,startup.png,template.xml}`
  (indexed-colour PNG for the icon; `check_vpk.py`-style validation catches mistakes).
- Title ID: 4 uppercase letters + 5 digits (e.g. `VDGA00001`). Keep the app's data/log
  directory (`ux0:data/<TITLE_ID>`) in sync with the VPK title ID (compile definition).
- Embedding a library with `add_subdirectory`: never use `${CMAKE_SOURCE_DIR}` inside the
  library (it points at the embedding project); expose a library source-dir variable, and
  set compile/link flags in the parent because directory-scoped options do not propagate
  upward.

## Deploy and log loop

- `install` (first time / assets): stage files under `ux0:/data/stage_<TID>/`, then
  `promote` to the app directory; fast loop: quit app, upload `eboot.bin` via FTP, verify
  sha256, launch, wait, fetch `ux0:/data/<TID>/log.txt`.
- `--log-wait=N` must cover the app run; an app still running means a partial log (fetch
  again later or use a longer wait for slow/uncapped runs).
- Keep the console reachable: never send VitaCompanion `destroy`/`reboot`. If the console
  sleeps (preflight fails), wake it and retry.
- Verify exit: log ends with a shutdown-complete line and there is no new `psp2core` dump
  on `ux0:/data/`.
- A device-side fatal error leaves `psp2core-*.psp2dmp`; check before/after deploys.
