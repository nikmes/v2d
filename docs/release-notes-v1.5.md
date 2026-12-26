# v2d 1.5.0 release notes

Additive core/files/system release (Sprint 16) closing the last non-3D/non-desktop
ledger area. No breaking API changes.

## Highlights (33 new raylib 6.5-dev functions)

- **Data utilities (9):** `CompressData`, `DecompressData` (raw DEFLATE via vendored
  `sdefl`/`sinfl`, quality 8, `MemAlloc`/`MemFree`, 64 MiB decompression cap),
  `EncodeDataBase64`, `DecodeDataBase64` (raylib size/padding conventions),
  `ComputeCRC32`, `ComputeMD5`, `ComputeSHA1`, `ComputeSHA256` (raylib static word
  arrays), `ExportDataAsCode` (`DataAsCode exporter v1.0` via `SaveFileText`).
- **File text, names, paths and working directory (10):** `UnloadFileText`,
  `FileTextFindIndex`, `FileTextReplace`, `IsFileNameValid`, `IsFileHidden`,
  `GetFileModTime` (`sceIoGetstat` UTC `SceDateTime` → Unix seconds),
  `GetPrevDirectoryPath`, `GetWorkingDirectory`, `ChangeDirectory`,
  `GetApplicationDirectory` (`"app0:/"`). `ChangeDirectory` provides a virtual working
  directory (Vita has no `chdir`): before any successful call the legacy read→`app0:` /
  write→`ux0:data/<TITLE>/` policy is unchanged; once set, all relative file paths join
  the cwd and explicit device paths pass verbatim.
- **File I/O callbacks (4):** `SetLoadFileDataCallback`, `SetSaveFileDataCallback`,
  `SetLoadFileTextCallback`, `SetSaveFileTextCallback` — consulted before built-in I/O
  when `fileName != NULL`; `NULL` restores built-in behaviour. Text load/save bypasses
  the binary callbacks.
- **Directory APIs (5):** `LoadDirectoryFiles`, `LoadDirectoryFilesEx`,
  `UnloadDirectoryFiles`, `GetDirectoryFileCount`, `GetDirectoryFileCountEx` —
  newlib POSIX `opendir`/`readdir`, raylib filters (`*.*`, `FILES*`, `DIRS*`, custom
  `.ext;...`), recursive scan (depth cap 16, path cap 1024), caller-`basePath`-prefixed
  output paths, two-pass `MemAlloc`/`MemFree` allocation, matching counts.
- **Platform stubs (5):** `IsFileDropped` (false), `LoadDroppedFiles` (`{0,NULL}`),
  `UnloadDroppedFiles` (no-op), `OpenURL` (rejects `'`, logs unsupported on PS Vita),
  `SwapScreenBuffer` (no-op, logged once; `EndDrawing` performs the flip).
- Added types `FilePathList`, `LoadFileDataCallback`, `SaveFileDataCallback`,
  `LoadFileTextCallback`, `SaveFileTextCallback`.

## Compatibility

- raylib 6.2: **493** `include/raylib.h` functions (468 shared with 6.2, `SetAudioPoolSize`
  6.5-dev only, 24 superset helpers); deliberately absent **151** (was 184); documented
  public functions **516**.
- Forward ledger vs raylib 6.5-dev: **469/630 (74.4%)**, 161 absent, 0 type mismatches
  (4 type-identical with parameter-name-only differences), 24 superset helpers, 23
  `v2d.h` extensions.
- Coverage by area: 2D drawing/shapes/camera **89/89**, textures/images/color **125/125**,
  text/fonts **59/59**, audio **67/67**, core/files/system **72/72** — all 100%. Remaining
  absent: 3D/shaders/VR/automation 106, PSP platform 9, window/input/desktop 46.

## Validation

- Host tests: **28/28** (`ctest --preset host`), including new `test_core_gaps`:
  CRC32/MD5/SHA1/SHA256 vectors (empty, "abc", 64-byte block), DEFLATE roundtrip and
  invalid-argument handling, Base64 RFC vectors/roundtrip, `ExportDataAsCode` golden
  text, file text find/replace, name/hidden/prev-dir helpers, virtual cwd/path
  resolution, datetime→Unix conversion, directory filters/recursion/count/list/unload
  on real temp dirs, and stub calls. Existing 27 tests unchanged.
- Release gate: `scripts/check_release.sh` green — host tests (28), no-GL, API docs (516),
  compat ledger check (469/161), 45 VPKs, frame invariants.
- Hardware (PCH-1000 fw 3.70, clocks 333/222/0/111): new example
  `examples/raylib_core_gaps` (`VITD00001`) — **51/51 PASS**, covering all 33 functions:
  hash vectors, DEFLATE roundtrip, Base64, `ExportDataAsCode` write/readback, save/load/
  find/replace text, name/hidden/prev-dir checks, default cwd/app directory, file modtime
  (`> 0` for saved file, `0` for missing), all four callbacks override and clear with
  built-in restore, app0 bundled `core_gaps/` listing (2 files), ux0 generated directory
  counts/lists for `*.*`/`FILES*`/`DIRS*`/`.txt`/recursive/missing, `ChangeDirectory` into
  `ux0:data/VITD00001/s16_cwd` with relative binary/text read/write and failure on a
  missing dir, dropped-file stubs, `OpenURL` (warning, no crash), `SwapScreenBuffer`
  (single INFO); 960×544 screenshot `core_gaps.png`, exports under
  `ux0:data/VITD00001/` (`core_data.h`, `s16_text.txt`, `s16_mtime.bin`, `s16_list/`,
  `s16_cwd/`), clean `shutdown: complete`.

## Known limitations

- Raw DEFLATE (RFC 1951) has no checksum: `DecompressData` relies on `sinflate`, so
  malformed input may decode to partial or zero bytes instead of returning an error; the
  64 MiB cap and invalid arguments return `NULL`. `CompressData` rejects empty/null data.
- `ComputeMD5`/`ComputeSHA1`/`ComputeSHA256` return static word arrays that are
  overwritten by the next call (raylib behaviour); NULL input with positive size returns
  zeroed words.
- The virtual working directory and file callbacks are main-thread only. Once
  `ChangeDirectory` succeeds it changes resolution for all v2d file helpers (relative
  writes under an `app0:` cwd fail); explicit device paths such as `ux0:data/...` are
  never rewritten. `GetFileModTime` treats `SceIoStat.st_mtime` as UTC.
- File callbacks bypass path resolution; buffers returned by `LoadFileData`/`LoadFileText`
  callbacks must be compatible with `MemFree`/`free`. `LoadDirectoryFiles*` output order
  is filesystem order (not sorted); recursion is capped at depth 16 and paths at 1024
  bytes. Directory APIs can list `app0:` and `ux0:` paths through newlib `dirent`.
- `OpenURL` does not launch a browser, dropped-file APIs are empty stubs, and
  `SwapScreenBuffer` is implicit in `EndDrawing` (manual frame control unsupported). The
  hardware verification example shares the `VITD00001` title/data directory; its
  close-time average fps reflects the one blocking `TakeScreenshot` readback.
