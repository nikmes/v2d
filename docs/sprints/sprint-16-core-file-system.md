# Sprint 16 — Core / files / system gaps

> Status: done (2026-12-26) · Depends on: S15 (v1.4.0) · Deliverable: the remaining 33
> raylib 6.5-dev functions in the **Core / files / system** ledger area, host tests +
> hardware evidence, ledger regenerated (469/630 implemented, 161 absent; Core 72/72),
> v1.5.0 release

## Goal

Close the **Core / files / system** ledger area (39/72 → 72/72), the last non-desktop,
non-3D backlog area. The 33 absent functions are:

- **Data utilities (9):** `CompressData`, `DecompressData`, `EncodeDataBase64`,
  `DecodeDataBase64`, `ComputeCRC32`, `ComputeMD5`, `ComputeSHA1`, `ComputeSHA256`,
  `ExportDataAsCode`.
- **File text, names, paths and working directory (10):** `UnloadFileText`,
  `FileTextFindIndex`, `FileTextReplace`, `IsFileNameValid`, `IsFileHidden`,
  `GetFileModTime`, `GetPrevDirectoryPath`, `GetWorkingDirectory`, `ChangeDirectory`,
  `GetApplicationDirectory`.
- **File I/O callbacks (4):** `SetLoadFileDataCallback`, `SetSaveFileDataCallback`,
  `SetLoadFileTextCallback`, `SetSaveFileTextCallback`.
- **Directory APIs (5):** `LoadDirectoryFiles`, `LoadDirectoryFilesEx`,
  `UnloadDirectoryFiles`, `GetDirectoryFileCount`, `GetDirectoryFileCountEx`.
- **Platform-behaviour stubs (5):** `IsFileDropped`, `LoadDroppedFiles`,
  `UnloadDroppedFiles`, `OpenURL`, `SwapScreenBuffer`.

Signatures come from `third_party/raylib_ref/raylib-6.5-dev.h`; behaviour follows raylib
6.5-dev `rcore.c` within v2d's PS Vita path policy (`app0:` read root,
`ux0:data/<TITLE_ID>/` write root) and a virtual working directory for `ChangeDirectory`.

## Scope / non-goals

- In scope: the 33 functions, the missing public types (`FilePathList` and the four file
  callback typedefs), vendored raw-DEFLATE helpers (`sdefl.h`/`sinfl.h`), portable core
  file/path utilities, callback hooks in the Vita file layer, host tests, a hardware
  verification example, ledger/docs updates, v1.5.0 release, lessons/recipes/skill.
- Non-goals: 3D/shaders/VR/automation (106), PSP `PSP_*` platform functions (9),
  window/input/desktop APIs (46, including mouse/clipboard/gestures and the window-setting
  group), changing the default read/write root policy when `ChangeDirectory` is never
  called, network/URL launching, native file drag-and-drop (no such Vita window feature),
  zlib/gzip container formats (raylib emits raw DEFLATE), streaming decompression beyond
  the 64 MiB raylib cap.

## Baseline and verified survey (2026-12-26)

- Ledger at v1.4.0: 436/630 implemented, 194 absent; Core/files/system 39/72 (33 absent
  above). Remaining absent types include `FilePathList` (`struct { unsigned int count;
  char **paths; }`); the four callback typedefs are absent from `include/raylib.h` too.
- `include/raylib.h` already declares the existing file/path surface: `LoadFileData`,
  `UnloadFileData`, `SaveFileData`, `FileExists`, `DirectoryExists`, `GetFileLength`,
  `LoadFileText`, `SaveFileText`, path string helpers (`GetDirectoryPath`,
  `GetFileNameWithoutExt`, `IsFileExtension`, `IsPathAbsolute`), `MakeDirectory`,
  `FileCopy/Move/Remove/Rename`, `MemAlloc/MemFree`, and `TextReplaceAlloc` in
  `src/core/v2d_text_helpers.c`.
- `src/platform/vita/v2d_vita_file.c` owns resolution (`resolve_read_path`:
  relative → `app0:<path>`, `resolve_write_path`: relative → `ux0:data/<TITLE>/<path>`,
  explicit device paths verbatim), `LoadFileData`/`SaveFileData`/`FileExists`/
  `DirectoryExists`/`GetFileLength`/`LoadFileText`/`SaveFileText`/`MakeDirectory`/
  `FileCopy`/`FileMove`/`FileRemove`/`FileRename`. `LoadFileText` allocates via `MemAlloc`
  and the file helpers use `sceIo*`; no callbacks or directory listing exist yet.
- `src/core/v2d_path.c` has portable path helpers (`v2d_path_is_device`,
  `v2d_path_is_relative`, `v2d_path_join`, `GetFileExtension`, `GetFileName`,
  `GetFileNameWithoutExt`, `GetDirectoryPath`, `IsFileExtension`, `IsPathAbsolute`) and is
  host-tested by `tests/test_path.c` (link-only; no platform files on host).
- VitaSDK newlib provides `opendir`/`readdir`/`closedir` (`<dirent.h>`, `d_name`) and
  `sceIoGetstat`/`SceIoStat` (`st_mtime` = `SceDateTime {year, month, day, hour, minute,
  second, microsecond}`); S13's METracker port recorded that newlib POSIX I/O works on
  `app0:` and `ux0:` (LL-073). `src/platform/vita/v2d_vita_file.c` already uses
  `sceIoGetstat`/`SCE_S_ISREG/ISDIR`.
- Reference source `/tmp/nikmes-check/raylib/src/rcore.c` (6.5-dev, commit `ea2b90d`) was
  read for exact semantics: `ExportDataAsCode` (`DataAsCode exporter v1.0`), Base64
  encode/decode (including `outputSize` with NUL for encode), CRC32/MD5/SHA1/SHA256 static
  word arrays, raw DEFLATE via `sdefl`/`sinfl` (`sdeflate` quality 8, 64 MiB decompression
  cap), directory scan/count filters (`*.*`, `FILES*`, `DIRS*`, custom extensions),
  `IsFileNameValid`, `IsFileHidden`, `GetPrevDirectoryPath`, `GetFileModTime`, callback
  hooks before built-in I/O, and dropped-file/`OpenURL`/`SwapScreenBuffer` platform
  functions. `rcore.c`'s `LoadFileData`/`SaveFileData` invoke custom callbacks before the
  built-in implementation; `LoadDirectoryFilesEx` scans twice (count, then fill).
- Third-party: raylib ships `external/sdefl.h` and `external/sinfl.h` (Micha Mettke, dual
  MIT/public domain, ANSI C90, raw DEFLATE) — permissive and suitable for vendoring with
  attribution/hashes in `third_party/NOTICE`; no sdefl/sinfl copy exists in v2d yet.
- Host tests currently 27/27; no host test covers the Vita-only file layer. Hardware loop
  facts unchanged (PCH-1000 fw 3.70, 192.168.0.109, `VITD00001`, FPS overlay at
  `(5..88,5..24)` avoided by probes).

## Pinned decisions (2026-12-26, D-058)

### S16-T0 — Public types, header and data utilities (9 functions)

- Header additions to `include/raylib.h` (exact raylib 6.5-dev names/types):
  `typedef struct FilePathList { unsigned int count; char **paths; } FilePathList;`,
  `LoadFileDataCallback`, `SaveFileDataCallback`, `LoadFileTextCallback`,
  `SaveFileTextCallback`, plus declarations for all 33 functions with exact signatures.
  Expected ledger after implementation: **469/630 implemented, 161 absent, Core 72/72**,
  total declared raylib.h functions 493, documented public functions 516, tracked absent
  types 27 → 26 (FilePathList added).
- Vendor `third_party/sdefl/sdefl.h` and `third_party/sdefl/sinfl.h` (MIT/public domain,
  pin sha256 + source commit in `third_party/NOTICE`); compile exactly one implementation
  unit (`v2d_data_utils.c` with `SDEFL_IMPLEMENTATION`/`SINFL_IMPLEMENTATION`, or a
  dedicated wrapper `.c`) and define `SDEFL_NO_STDLIB`-style options only if verified on
  GCC 15/Vita (no allocation inside sdefl/sinfl; caller supplies the output buffer).
- `v2d_data_utils.c` (new core file, host-tested):
  - `CompressData(data, dataSize, compDataSize)`: raw DEFLATE (`sdeflate` level 8, same as
    raylib), `sdefl_bound(dataSize)` output allocated with `MemAlloc`; `*compDataSize=0`
    on entry; invalid `compDataSize`/NULL data/negative size → warning, NULL; output is
    freed with `MemFree` (no zlib/gzip header).
  - `DecompressData(compData, compDataSize, dataSize)`: raw DEFLATE via `sinflate`,
    growing output buffer from 64 KiB (or `compDataSize*4` if larger) up to raylib's
    64 MiB `MAX_DECOMPRESSION_SIZE` limit, copying the exact-size result into a
    `MemAlloc` buffer and wiping/freeing the temporary; invalid args/allocation/cap
    failure → warning, `*dataSize=0`, NULL (raw DEFLATE has no checksum, so malformed
    input may decode to partial/zero bytes rather than NULL — documented).
  - `EncodeDataBase64(data, dataSize, outputSize)`: RFC 4648 alphabet, `outputSize`
    includes the trailing NUL (raylib convention), '=' padding, `MemAlloc` result; invalid
    `outputSize`/NULL data → NULL/*0; empty input returns `""` (size 1).
  - `DecodeDataBase64(text, outputSize)`: raylib decode table (`A-Z a-z 0-9 + /`, other
    chars map to 0), handles trailing '=', `maxOutputSize = 3*(len/4)` allocation,
    returns `MemAlloc` buffer and `*outputSize = 3*(len/4) - padding` (clamped >= 0);
    NULL/too-short input → NULL/*0 or empty per raylib, never reads past NUL.
  - `ComputeCRC32`: standard IEEE CRC-32 (`0xCBF43926` for "123456789").
  - `ComputeMD5`/`ComputeSHA1`/`ComputeSHA256`: return pointers to static
    `unsigned int[4/5/8]` arrays matching raylib's word layout/endianness; NULL data with
    size > 0 → warning + zeroed static array; empty non-NULL input hashes the empty
    message; tests pin exact word values for `""`, `"abc"`, `"123456789"` and a 64-byte
    boundary block.
  - `ExportDataAsCode(data, dataSize, fileName)`: raylib `DataAsCode exporter v1.0`
    banner, `#define <NAME>_DATA_SIZE N`, `static unsigned char <NAME>_DATA[
    <NAME>_DATA_SIZE] = { ... };` with 20 bytes/line, lowercase `0x%x` tokens; name from
    `GetFileNameWithoutExt`, ASCII-uppercased, `. - ? ! +` replaced with `_`; write via
    `SaveFileText`; `dataSize <= 0` or NULL → warning, false (avoids raylib's `data[-1]`
    read); allocation failure → false.

### S16-T1 — File text, names, paths, working directory and mod time (10 functions)

- `UnloadFileText(text)`: `MemFree(text)` (matches `LoadFileText`'s `MemAlloc`); NULL safe.
- `FileTextFindIndex(fileName, search)`: `FileExists` → `LoadFileText` → `strstr`; returns
  index or -1; NULL args/file missing/unreadable → -1; frees text.
- `FileTextReplace(fileName, search, replacement)`: `FileExists`, `LoadFileText`,
  `TextReplaceAlloc` (existing core helper), `SaveFileText`; returns 0 on saved success,
  -1 otherwise; NULL args/empty search/missing file → -1; frees both buffers.
- `IsFileNameValid(fileName)`: exact raylib rules — reject `< > : " / \ | ? *`, bytes
  `< 32`, and names consisting only of periods; NULL/empty returns `true` (raylib quirk,
  documented and tested).
- `IsFileHidden(filePath)`: basename after the last `/` or `\` starts with `.` and is not
  `.`/`..`; NULL → false (raylib relies on POSIX, guard here).
- `GetPrevDirectoryPath(dirPath)`: raylib algorithm with a static 1024-byte buffer
  (`V2D_MAX_PATH`), `IsPathFile(dirPath)` file detection, skip trailing separator,
  device prefixes handled by the slash scan (`app0:/res/a.png` → `app0:/res`,
  `ux0:data/TITLE/saves` → `ux0:data/TITLE`, `app0:/` → empty); NULL → "".
- **Virtual working directory** (Vita has no process `chdir`; core state in `v2d_path.c`,
  main-thread only):
  - Default (unset): legacy policy unchanged — relative reads → `app0:<path>`, relative
    writes → `ux0:data/<TITLE_ID>/<path>`, explicit device paths verbatim.
  - `GetWorkingDirectory()` returns the stored virtual cwd, or `"app0:/"` before any
    successful `ChangeDirectory`.
  - `GetApplicationDirectory()` returns static `"app0:/"` (trailing separator like
    raylib).
  - `ChangeDirectory(dirPath)`: NULL/empty → -1 warning; relative path joins current cwd
    (default `app0:/`); normalize trailing slashes (keep `"app0:/"`/`"ux0:/"` roots),
    require `DirectoryExists`, store up to 1023 bytes, log INFO; failure leaves the
    previous cwd and returns -1. Once set, **all v2d file operations** resolve relative
    paths by joining cwd + path and passing the result verbatim (so a cwd on `ux0:` makes
    relative writes work there, and a cwd on `app0:` makes relative writes fail), explicit
    device paths unaffected. `v2d_path.c` exports `v2d_path_resolve_read/write` and
    `v2d_path_get_cwd/set_cwd`; `v2d_vita_file.c` drops its private resolvers and calls
    them. Existing examples/tests never call `ChangeDirectory`, so their paths stay
    identical.
- `GetFileModTime(fileName)`: Vita platform layer resolves the read path, calls
  `sceIoGetstat`, returns `0` on failure; converts `SceIoStat.st_mtime` (`SceDateTime`
  UTC) to Unix seconds via a portable civil-date helper (`v2d__datetime_to_unix`, host
  golden-tested for epoch/leap years/month boundaries). Invalid/null → 0.

### S16-T2 — File I/O callbacks (4 functions)

- `SetLoadFileDataCallback`/`SetSaveFileDataCallback`/`SetLoadFileTextCallback`/
  `SetSaveFileTextCallback`: store callback pointers in `v2d_vita_file.c` (main-thread
  only, no locking; NULL clears). Matching raylib, the hooks are consulted before the
  built-in file I/O, only when `fileName != NULL`:
  - `LoadFileData` sets `*dataSize = 0`, then returns `loadFileData(fileName, dataSize)`
    when set; `UnloadFileData` frees returned memory with `free` (callbacks must allocate
    with `MemAlloc`/malloc-compatible memory).
  - `SaveFileData` returns `saveFileData(fileName, data, dataSize)` when set.
  - `LoadFileText` returns `loadFileText(fileName)` when set; result is freed by
    `UnloadFileText` (`MemFree`).
  - `SaveFileText` returns `saveFileText(fileName, text)` when set.
  - Callbacks bypass `app0:`/`ux0:` resolution and the virtual cwd; built-in path
    behaviour returns after clearing the callback with NULL. `SaveFileData` callback
    receives arguments before built-in NULL/dataSize validation (raylib order).

### S16-T3 — Directory APIs (5 functions)

- Portable `src/core/v2d_file_utils.c` using newlib POSIX `opendir`/`readdir`/`closedir`
  (`<dirent.h>`; verified available for `app0:`/`ux0:` paths in S13, LL-073) plus the
  public `IsPathFile`/`FileExists`/`IsFileExtension` helpers; path resolution comes from
  `v2d_path_resolve_read`; `V2D_MAX_PATH` 1024 (paths that do not fit are skipped with a
  warning); recursion depth cap 16.
- `LoadDirectoryFiles(dirPath)` = `LoadDirectoryFilesEx(dirPath, "*.*", false)`.
- `LoadDirectoryFilesEx(basePath, filter, scanSubdirs)`: skip `.`/`..`; classify entries
  with `IsPathFile` (file) vs directory; filters match raylib:
  - NULL/empty filter behaves like raylib: all files included, directories not listed
    (but still recursed when `scanSubdirs`);
  - `*.*` → all files and directories (and recurses when `scanSubdirs`);
  - `FILES*` → all files only, directories excluded from list but still recursed;
  - `DIRS*` → directories only, files excluded, still recursed;
  - custom extension list (e.g. `.txt;.bin`) → files matching `IsFileExtension` only,
    directories excluded from list, still recursed.
  - Output entry paths use the caller's `basePath` prefix (`basePath/name`), with one
    trailing separator on `basePath` normalized so there is no `//`; recursive entries use
    the same visible prefix; scanning uses resolved paths. Missing/unopenable directory
    logs a warning and returns `{0, NULL}`.
  - Two-pass (count then fill) like raylib, allocations with `MemAlloc`/`MemFree` (each
    path exact length+1, `paths` array `count * sizeof(char *)`); if a fill count differs
    or allocation fails, free the partial list and return `{0, NULL}` warning.
- `GetDirectoryFileCount` = `GetDirectoryFileCountEx(dirPath, "*.*", false)`;
  `GetDirectoryFileCountEx` uses the same traversal/filter rules and returns 0 with a
  warning on a missing/unopenable directory.
- `UnloadDirectoryFiles(files)`: `MemFree` each `paths[i]` then `paths`; safe on
  `{0, NULL}`; does not modify the caller's by-value `count`.

### S16-T4 — Platform-behaviour stubs (5 functions)

- `IsFileDropped()` → false; `LoadDroppedFiles()` → `{0, NULL}`;
  `UnloadDroppedFiles(files)` → safe no-op (Vita has no window file drag-and-drop;
  document).
- `OpenURL(url)`: no system browser launch on Vita homebrew; reject URLs containing `'`
  with raylib's warning message, otherwise log a warning that `OpenURL` is unsupported on
  PS Vita once per call and return (no crash, no SceAppMgr dependency).
- `SwapScreenBuffer()`: no-op because `EndDrawing` performs the display submit/flip; log
  one INFO on first call ("SwapScreenBuffer is implicit in EndDrawing; ignored"); callable
  before/after `InitWindow`; custom manual frame control is not supported (document).
- All five are declared and callable (not silent no-ops for declarations); they count as
  implemented with documented limits in `docs/api.md`.

### S16-T5–T7 — Tests, hardware verification, release

- Host tests: new `tests/test_core_gaps.c` (data vectors, Base64, DEFLATE roundtrip/
  corrupt/64 MiB cap, ExportDataAsCode golden text/filename sanitization, file text
  helpers with POSIX/stubbed I/O, path/cwd resolution, directory list/count/filter/
  recursion/unload on real temp dirs with test-local stdio + dirent implementations) and
  `test_path.c` additions for `v2d_path_resolve_*`/virtual cwd; zero-allocation not
  applicable to load-time APIs; existing 27 tests must stay green (host test count 28).
- Hardware example `examples/raylib_core_gaps` (`VITD00001`, PCH-1000 fw 3.70): runs all
  33 functions with PASS/FAIL log lines — hash vectors, DEFLATE roundtrip, Base64,
  `ExportDataAsCode` to `ux0:data/VITD00001/`, save/load/find/replace text,
  name/hidden/prev-dir checks, default working/application directory, `ChangeDirectory`
  into a created `ux0:data/VITD00001/s16_cwd` dir with relative read/write, `GetFileModTime
  > 0` (and changes after rewrite) / 0 for missing, all four I/O callbacks override then
  clear, directory listing of bundled app0 assets and generated ux0 files with
  `*.*`/`FILES*`/`DIRS*`/custom extension/recursive counts matched against
  `GetDirectoryFileCount*`, `UnloadDirectoryFiles`, dropped-file stubs, `OpenURL`,
  `SwapScreenBuffer`; draw status, screenshot `core_gaps.png` (960×544), clean
  `shutdown: complete`.
- Ledger / docs: regenerate ledger (469 implemented / 161 absent, Core 72/72, 0
  mismatches), update `docs/api.md` (remove Core absent list = 33 rows gone; absent 184→151
  against 6.2? recompute from header; add rows/conventions for cwd, callbacks, directory
  filters, DEFLATE/Base64/hash, stubs; documented 516), design D-058 results → D-059,
  release notes v1.5.0, plan/README/index/sprints README, lessons LL-084+, recipe
  `raylib-core-file-system-gaps.md`, skill refs + `install_skill.sh`, `check_release.sh`
  green (28 tests, 45 VPKs after the new example), annotated tag `v1.5`.

## Implementation readiness review (2026-12-26)

Checked against tree `b93a5d8` (v1.4.0 + S16 plan):
- **Header/protocol:** all 33 signatures and the five missing types (`FilePathList` +
  four callback typedefs) were copied from `third_party/raylib_ref/raylib-6.5-dev.h`;
  declaring them alone made the ledger report 469/630 implemented, 161 absent, 0 type
  mismatches — signatures match before any body was written (Core 39/72 → 72/72 declared).
- **File layer:** `src/platform/vita/v2d_vita_file.c` held private `resolve_read_path`/
  `resolve_write_path`; S16 moves resolution to `v2d_path.c` (shared by platform file and
  core directory code) with a weak `v2d_user_dir()` fallback (`ux0:data/V2D`) so host tests
  link without platform files. Built-in `LoadFileText`/`SaveFileText` called the public
  binary functions, which would let a binary callback hijack text I/O; split into static
  `load_file_data_builtin`/`save_file_data_builtin` helpers before adding hooks.
- **Data:** raylib's external `sdefl.h`/`sinfl.h` are dual MIT/public domain; vendored
  with hashes. `struct sdefl` is ~1 MB (heap `MemAlloc`, not stack). `sinflate` has no
  error status (returns partial/0 bytes for malformed raw DEFLATE) — documented and tests
  don't assume integrity. Base64/DataAsCode/hash word layouts were read from the 6.5-dev
  `rcore.c` reference.
- **Directories/Vita:** newlib `<dirent.h>` `opendir`/`readdir`/`closedir` exist and were
  proven on `app0:`/`ux0:` by S13 (LL-073); scanned paths use resolved read paths while
  output paths keep the caller `basePath`; `SceIoStat.st_mtime` is `SceDateTime`
  (`year..second`) converted by a host-tested civil-date helper. 1024-byte path cap and
  depth-16 recursion cap align with existing `v2d_path` buffers.
- **Hardware loop:** console reachable (PCH-1000 fw 3.70, 192.168.0.109), `VITD00001`;
  example bundles two small app0 fixtures and generates ux0 trees; probes/text avoid the
  top-left FPS overlay.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S16-T0 | Public types + header declarations (33) + data utilities: hashes, DEFLATE, Base64, `ExportDataAsCode` | types compile; CRC/MD5/SHA vectors, Base64 RFC vectors + raylib size quirks, DEFLATE roundtrip/corrupt/64 MiB cap, DataAsCode golden text; host tests green | done — `FilePathList` + 4 callback typedefs + all 33 declarations; vendored `third_party/sdefl/{sdefl,sinfl}.h` (dual MIT/public domain, NOTICE updated); `v2d_data_utils.c`: CRC32/MD5/SHA1/SHA256 word-array vectors (empty/`abc`/64-byte block), raw DEFLATE roundtrip + invalid args, Base64 RFC/roundtrip, `DataAsCode exporter v1.0` golden text; host `test_core_gaps`; hardware `crc32`, `md5`, `sha1`, `sha256`, `deflate_roundtrip`, `base64`, `export_data_code`, `export_data_code_readback` PASS |
| S16-T1 | File text helpers (`UnloadFileText`, `FileTextFindIndex`, `FileTextReplace`), name/hidden/prev-dir helpers, `GetApplicationDirectory`, virtual `GetWorkingDirectory`/`ChangeDirectory`, `GetFileModTime` UTC conversion | raylib bounds/quirks tested; virtual cwd resolution + default legacy policy preserved; modtime conversion golden + hardware file mtime check | done — `v2d_file_utils.c` text/name/path/cwd helpers; `v2d_path.c` virtual cwd + `v2d_path_resolve_read/write` (platform file switched to shared resolvers); `v2d_time.c` `v2d_datetime_to_unix`; `v2d_vita_file.c` `GetFileModTime` via `sceIoGetstat`; host tests + hardware `save_text`, `text_find`, `text_replace`, `text_replace_readback`, `filename_valid`, `file_hidden`, `prev_dir`, `app_dir`, `working_dir_default`, `modtime_value`, `modtime_missing`, `cd_*` PASS |
| S16-T2 | File I/O callback setters + hooks in `LoadFileData`/`SaveFileData`/`LoadFileText`/`SaveFileText` | callbacks invoked before built-in I/O, NULL restores built-in, header types match; hardware callback override/clear checks | done — callback globals/setters in `v2d_vita_file.c`; hooks before built-in when `fileName != NULL`; static builtin binary helpers keep text/binary callbacks independent; hardware `callback_load_data`, `callback_save_data`, `callback_load_text`, `callback_save_text`, `callback_clear`, `callback_cleared_builtin` PASS |
| S16-T3 | Directory APIs: `LoadDirectoryFiles`, `LoadDirectoryFilesEx`, `UnloadDirectoryFiles`, `GetDirectoryFileCount`, `GetDirectoryFileCountEx` | host temp-dir tests for filters `*.*`/`FILES*`/`DIRS*`/custom/recursive/count-match/unload; hardware app0 + ux0 listing checks | done — portable `v2d_file_utils.c` using newlib `opendir`/`readdir`/`closedir`, raylib filters (NULL filter files-only + recursion), depth 16/path 1024 caps, two-pass `MemAlloc`/`MemFree`, count parity, safe unload; host temp-dir tests for all filters/recursion/missing; hardware `dir_count_app0`, `dir_list_app0`, `dir_count_ux0`, `dir_count_files`, `dir_count_dirs`, `dir_count_ext`, `dir_list_recursive`, `dir_list_dirs`, `dir_missing`, `dir_missing_list` PASS |
| S16-T4 | Platform stubs: `IsFileDropped`, `LoadDroppedFiles`, `UnloadDroppedFiles`, `OpenURL`, `SwapScreenBuffer` | callable without crash; documented limits; hardware checks | done — false/`{0,NULL}`/no-op dropped files; `OpenURL` rejects `'` and logs unsupported on PS Vita; `SwapScreenBuffer` logged no-op (implicit in `EndDrawing`); host + hardware `dropped_files`, `dropped_list`, `platform_stubs` PASS; log shows OpenURL warning and single SwapScreenBuffer INFO |
| S16-T5 | Host tests + docs/ledger update (api.md, design notes, ledger `--check` 469/161, Core 72/72, documented 516) | `ctest --preset host` green (28 tests); ledger check green; `check_no_gl` green | done — host 28/28 (`test_core_gaps` + `test_path` additions); API docs 516; ledger 469/630 (161 absent; Core 72/72, 0 mismatches; 4 param-name-only); `check_no_gl.sh` green |
| S16-T6 | Hardware verification example `examples/raylib_core_gaps` on PCH-1000 fw 3.70: all 33 functions, app0/ux0 directory scans, cwd/relative I/O, callbacks, modtime, exports, screenshot, stats/clean close | PASS log lines, clean `shutdown: complete`, export/a listing evidence under `ux0:data/VITD00001/` | done — `examples/raylib_core_gaps` (`VITD00001`, PCH-1000 fw 3.70): **51/51 PASS**, 960×544 `core_gaps.png`, exports `core_data.h`/`s16_text.txt`/`s16_mtime.bin`/`s16_list/`/`s16_cwd/` under `ux0:data/VITD00001/`, clean `shutdown: complete` |
| S16-T7 | Release v1.5.0: version bump, release notes, D-058 results (D-059), LL/recipe/skill, `check_release.sh`, tag `v1.5` | `check_release.sh` green; tag on verified tree; skill diff empty; docs current | done — v1.5.0, `docs/release-notes-v1.5.md`, D-059 results, LL-084..LL-088, recipe `raylib-core-file-system-gaps.md`, skill refs updated+installed (diff empty), `check_release.sh` green, annotated tag `v1.5` |

## Implementation order

1. **S16-T0** header types + data utilities (`v2d_data_utils.c`, sdefl/sinfl, host tests)
   — pure portable, no platform risk.
2. **S16-T1** path/virtual cwd helpers in `v2d_path.c` + file text/name functions + modtime
   conversion (host tests; platform file switch to shared resolvers).
3. **S16-T2** callback hooks in `v2d_vita_file.c` (after path resolver switch).
4. **S16-T3** directory API (`v2d_file_utils.c`, POSIX dirent, host temp-dir tests).
5. **S16-T4** platform stubs; **S16-T5** host tests/docs/ledger; **S16-T6** hardware
   example; **S16-T7** v1.5.0 release.

## Exit criteria

- [x] All 33 Core/files/system functions declared with exact raylib 6.5-dev signatures
      and implemented; Core ledger 72/72 (100%), total 469/630, 161 absent, 0 mismatches;
      `FilePathList` and callback typedefs present.
- [x] Host tests green (28/28) including data vectors/DEFLATE/Base64/DataAsCode, file
      text/name/path/virtual cwd tests, directory filter/recursion/count/unload tests;
      existing tests unchanged and green.
- [x] Hardware verification example passes on PCH-1000 fw 3.70: all 33 checks PASS,
      app0 + ux0 directory scans and relative cwd I/O verified, `GetFileModTime > 0`,
      callbacks override/clear verified, clean `shutdown: complete`, screenshot 960×544
      and exports/list evidence under `ux0:data/<TITLE>/`.
- [x] v1.5.0 release: release notes, api.md, design D-058/D-059, plan/README/index, LL,
      recipe, skill updated + installed (diff empty), annotated tag `v1.5`.

## Lessons and recipes

- LL entries for virtual cwd over device paths (default legacy split vs explicit cwd),
  raylib hash static buffers/endianness and Base64 size conventions, raw DEFLATE via
  sdefl/sinfl with the 64 MiB decompression cap, directory filters/count parity and
  `unload` ownership, file I/O callback precedence/free rules, desktop-behaviour stubs on
  Vita (dropped files, OpenURL, SwapScreenBuffer), SceDateTime → Unix UTC conversion.
- Recipe `raylib-core-file-system-gaps.md` (data utils, directory scan, virtual cwd,
  callbacks, modtime, stubs); update `docs/recipes/README.md`.
- Skill: update `docs/skill/psvitadeveloper/references/{raylib-compat-and-testing,
  toolchain-and-deploy, hardware}.md` as applicable; re-run `scripts/install_skill.sh`,
  verify diff empty.

## Notes

- Created from the v1.4.0 ledger (Core/files/system 39/72, 33 absent) and a survey of
  `src/platform/vita/v2d_vita_file.c`, `src/core/v2d_path.c`, `src/core/v2d_text_helpers.c`,
  raylib 6.5-dev `rcore.c`/`rcore_psp.c`, VitaSDK `dirent.h`/`iofilemgr.h`, and the
  vendored raylib external `sdefl.h`/`sinfl.h` headers; no implementation started.
- After S16, the only absent areas are 3D/shaders/VR/automation (106), PSP platform (9)
  and window/input/desktop (46); the Core area is complete.
- Implementation deviations recorded: malformed raw DEFLATE may decode to partial/0 bytes
  (`sinflate` has no error status; raw DEFLATE has no checksum); `CompressData` rejects
  empty input; NULL/empty directory filter matches raylib (files only, dirs recursed but
  not listed); host tests do not cover the Vita-only callback setters/modtime (hardware
  example does); the example's 120-frame close average (23.77 fps, 5.05 s) includes one
  blocking `TakeScreenshot` (LL-074).
