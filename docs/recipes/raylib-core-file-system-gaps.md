# Raylib core, file and system gap functions

**When** — you need the raylib 6.5-dev core/files/system surface on a console without a
process `chdir` or desktop browser: data utilities, file text/path helpers, file I/O
callbacks, directory listing/count, modtime, and platform-behaviour stubs. Companion to
[raylib-62-helper-surface-and-image-formats.md](raylib-62-helper-surface-and-image-formats.md).

**Prerequisites** — existing `LoadFileData`/`SaveFileData`/`LoadFileText`/`SaveFileText`,
path helpers (`v2d_path.c`), `MemAlloc`/`MemFree`, newlib `<dirent.h>` (VitaSDK),
`SceIoStat`/`sceIoGetstat`, vendored raw-DEFLATE headers (`sdefl.h`/`sinfl.h`, dual
MIT/public domain).

## Steps

1. **Header/types**: add `FilePathList { unsigned int count; char **paths; }` and
   `LoadFileDataCallback`/`SaveFileDataCallback`/`LoadFileTextCallback`/
   `SaveFileTextCallback`; declare all 33 functions with exact signatures.
2. **Data utilities (`v2d_data_utils.c`)**
   - Vendored raw DEFLATE: `#define SDEFL_IMPLEMENTATION`/`SINFL_IMPLEMENTATION` in one
     core unit; heap-allocate `struct sdefl` (~1 MB); `CompressData` uses `sdefl_bound`,
     `sdeflate(..., 8)`, `MemAlloc` output; `DecompressData` grows a zeroed buffer from
     64 KiB up to 64 MiB, copies the exact result with `MemAlloc`, wipes/frees temp.
   - Hashes: CRC32 bitwise IEEE; MD5/SHA1/SHA256 streaming with 64-byte blocks and
     64-bit bit length; static `unsigned int[4/5/8]` returns matching raylib word layout
     (MD5 little-endian words; SHA big-endian-value integers); NULL input → zeroed static.
   - Base64: RFC 4648 encode with `outputSize` including NUL; decode allocates
     `3*(len/4)`, applies trailing `=` padding and raylib table (unknown chars → 0),
     reports `3*(len/4) - padding`.
   - `ExportDataAsCode`: `DataAsCode exporter v1.0` banner, sanitized uppercase name,
     macros/array with 20 bytes/line, `SaveFileText`; reject empty data.
3. **Paths/virtual cwd (`v2d_path.c`)**
   - Add `v2d_path_resolve_read/write`, `v2d_path_get_cwd/cwd_active/set_cwd`.
   - Default (unset): relative read → `app0:<path>`, write → `ux0:data/<TITLE>/<path>`;
     explicit device paths verbatim. Set: join cwd + relative path for both; store cwd
     normalized (strip trailing separators but keep `device:/`), max 1023 bytes.
   - `GetWorkingDirectory()` returns stored cwd or `"app0:/"`; `GetApplicationDirectory()`
     returns `"app0:/"`. `ChangeDirectory` resolves relative against current/default cwd,
     validates `DirectoryExists`, returns 0/-1 without changing cwd on failure.
   - Platform file layer calls the shared resolvers (delete private ones).
4. **File helpers (`v2d_file_utils.c`)**
   - `UnloadFileText` = `MemFree`; `FileTextFindIndex`/`Replace` via `FileExists`,
     `LoadFileText`, `TextReplaceAlloc`, `SaveFileText`.
   - `IsFileNameValid`/`IsFileHidden`/`GetPrevDirectoryPath` match raylib rules and quirks
     (NULL/empty filename valid; basename dot check; static 1024 buffer).
   - `GetFileModTime` (platform): resolve read path, `sceIoGetstat`, convert
     `st_mtime` (`SceDateTime`) with a civil-date → Unix helper (UTC), 0 on failure.
5. **Callbacks (`v2d_vita_file.c`)**
   - Store four pointers; setters accept NULL. In public `Load/SaveFileData/Text`, when
     `fileName != NULL` and the matching callback is set, call it first.
   - Keep static `load_file_data_builtin`/`save_file_data_builtin` and make text built-ins
     use them so binary callbacks do not hijack text I/O (and vice versa).
6. **Directory APIs (`v2d_file_utils.c`)**
   - `opendir`/`readdir`/`closedir` on resolved read path; skip `.`/`..`; classify
     entries with `IsPathFile`; filters `*.*`/`FILES*`/`DIRS*`/custom extension,
     `NULL`/empty = all files (directories not listed but recursed).
   - Two-pass count/fill; `MemAlloc` count array + exact-length strings; output paths use
     caller `basePath` prefix (normalized separator); caps 1024 path / depth 16; destroy
     partial list on failure/count mismatch; `UnloadDirectoryFiles` frees entries+array.
7. **Stubs**: `IsFileDropped` false; `LoadDroppedFiles` `{0,NULL}`; `UnloadDroppedFiles`
   no-op; `OpenURL` rejects `'` with warning, logs unsupported; `SwapScreenBuffer` no-op
   logged once (`EndDrawing` flips).

## Verify

- Host: `ctest --preset host` (28/28) — `test_core_gaps` covers hash/CRC vectors
  (empty, `abc`, 64-byte block), DEFLATE roundtrip, Base64 RFC/roundtrip, DataAsCode
  golden text, text find/replace, name/hidden/prev-dir, virtual cwd resolution,
  datetime→Unix, temp-dir directory counts/lists for all filters/recursion/unload;
  `test_path` covers default resolution helpers.
- Hardware example `examples/raylib_core_gaps` (`VITD00001`, PCH-1000 fw 3.70):
  **51/51 PASS** — hash/base64/deflate/data-code, app0 2-file listing, ux0
  counts/lists/filters/missing, `ChangeDirectory` relative binary/text I/O and failure,
  `GetFileModTime > 0` / missing 0, callbacks override+clear, stubs, `core_gaps.png`
  960×544, clean `shutdown: complete`.

## Pitfalls

- Raw DEFLATE has no checksum; `sinflate` returns partial/0 bytes for corrupt input
  (LL-086). Don't present it as integrity checking.
- Hash outputs are static and word-layout-dependent; compare integer words, not digest
  bytes for SHA (LL-087).
- Code exporter appends `_DATA_SIZE`/`_DATA` to the sanitized basename, so
  `test-data.h` yields `TEST_DATA_DATA_SIZE` (double suffix).
- Text built-ins calling public binary loaders would honor the wrong callback; use the
  builtin helpers (LL-088).
- Directory scanning output prefix is the caller's `basePath`, not the resolved device
  path; `NULL` filter lists files only (raylib); missing dirs warn once per call.
- `ChangeDirectory` changes resolution for every relative file call; test default
  behaviour before calling it and keep device paths explicit for post-cwd operations.
