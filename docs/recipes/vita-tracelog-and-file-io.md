# Recipe — TraceLog, file helpers, paths and weak heap defaults

**When:** adding logging/file APIs to a Vita library or app (S01).

**Prerequisites:** writable root `ux0:data/<TITLE>/`; `sceIo*` from SceIofilemgr and
`sceKernelExitProcess` from SceLibKernel stubs.

## Steps

1. **Weak startup defaults:** put
   `__attribute__((weak)) unsigned int _newlib_heap_size_user = 32u << 20;` and
   `__attribute__((weak)) const unsigned int sceUserMainThreadStackSize = 1u << 20;` in a
   library source object (`v2d_vita_runtime.c`). An example that needs another value
   defines strong symbols with the same names; the linker picks the strong one.
2. **TraceLog (raylib-compatible):** `TraceLogLevel` values `LOG_ALL..LOG_NONE`,
   `TraceLog(int logLevel, const char *text, ...)`, `SetTraceLogLevel(int)`,
   `SetTraceLogCallback(TraceLogCallback)` with
   `typedef void (*TraceLogCallback)(int logLevel, const char *text, va_list args)`.
   Default threshold `LOG_INFO`; a callback receives the raw format + `va_list`; the
   default sink formats `"<LEVEL>: <message>\n"` and writes both `ux0:data/<TITLE>/log.txt`
   and `sceClibPrintf`. Keep the level filter in portable code
   (`src/core/v2d_log.c`) so it is host-tested.
3. **File helpers (raylib signatures):**
   - `LoadFileData(name, &size)`: `sceIoGetstat` → require `SCE_S_ISREG`, `malloc(size)`,
     read loop, `*dataSize=0` + NULL on any failure.
   - `UnloadFileData(ptr)`: `free`.
   - `SaveFileData(name, data, size)`: `SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC`, write loop,
     true only if all bytes written.
   - `FileExists`: `SceIoStat` + `SCE_S_ISREG(st.st_mode)` (not directories).
   - `DirectoryExists`: `SceIoStat` + `SCE_S_ISDIR(st.st_mode)`.
   - `GetFileLength`: regular file only, `int` size or 0 on failure.
4. **Paths (updated in S10):** device/absolute paths (`app0:`, `ux0:`, `/...`) pass
   verbatim; **relative read paths resolve to `app0:<path>`** (so VPK files such as
   `resources/foo.png` work) and **relative write paths resolve under
   `ux0:data/<TITLE>/`** (`LoadFileData`/`FileExists`/`DirectoryExists`/
   `GetFileLength` read-resolve; `SaveFileData`/`MakeDirectory`/`FileRemove`/
   `FileRename`/`FileCopy`/`FileMove` write-resolve; `MakeDirectory`/`FileCopy`/
   `FileMove` create parent directories). Expose `v2d_user_dir()` = `ux0:data/TITLE`;
   create the data root and `shaders/` at init (`v2d__ensure_data_dir()`). Keep pure
   path helpers (device detection, relative check, join, truncation, `GetFileName*`,
   `GetDirectoryPath`, `IsFileExtension`) in `src/core/v2d_path.c`.
5. **Lifecycle:** `CloseWindow` cleans up, logs `shutdown: complete`, closes the log
   file, then calls `sceKernelExitProcess(0)`. `WindowShouldClose()` returns true when
   `v2d_request_close()` was called or init failed.

## Verify

- Host tests: `test_log` (level filter + prefixes), `test_path` (device/relative/join/
  truncate), `test_lifecycle` (close flag).
- Hardware log contains `INFO: file roundtrip: save=1 exists=1 len=30 dir=1 load=30
  content=1`; a `LOG_DEBUG` line is absent at default `LOG_INFO`.
- Hardware run exits cleanly: log ends `shutdown: complete`, no new `psp2core` dump.
- `nm` on an example that omits overrides shows `w _newlib_heap_size_user`; an example
  with strong definitions still builds and runs.

## Pitfalls

- `SceIoStat.st_mode` is not a POSIX mode: use `SCE_S_ISREG` / `SCE_S_ISDIR`.
- Do not use `fopen` for data paths if you want exact `sceIo` error codes; use `sceIo*`.
- Writing to `app0:` fails (read-only); write only under `ux0:data/<TITLE>/`.
- `CloseWindow` must flush/close the log before `sceKernelExitProcess(0)`.

## Code

`src/platform/vita/v2d_vita_log.c`, `v2d_vita_file.c`, `v2d_vita_runtime.c`,
`v2d_vita_window.c`; `src/core/v2d_log.c`, `v2d_path.c`, `v2d_lifecycle.c`.
