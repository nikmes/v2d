# Recipe — runtime Cg shader compile and GXP cache with SceShaccCg

**When:** the library needs a native GXM shader program without offline `psp2cgc`.

**Prerequisites:** `libSceShaccCg_stub` linked; the user's `libshacccg.suprx` on the
console at `ur0:data/external/libshacccg.suprx` or `ur0:data/libshacccg.suprx`
(never bundle it); Cg sources embedded as byte arrays (`tools/embed_shaders.py`).

## Steps

1. **Cache path first:** hash the Cg source (FNV-1a + a version tag) and look for
   `ux0:data/VITD00001/shaders/<name>_<hash>.gxp`. Load it, validate with
   `sceGxmProgramCheck`, `sceGxmProgramGetType` (matches VP/FP) and
   `sceGxmProgramGetSize <= blob_size`. If valid, skip the compiler entirely (LL-004).
2. **Load the module only on a cache miss:**
   `sceKernelLoadStartModule("ur0:data/external/libshacccg.suprx", 0, NULL, 0, NULL,
   NULL)`, then `ur0:data/libshacccg.suprx`; log failures with the returned code.
3. **Allocator:** `sceShaccCgSetDefaultAllocator(cg_malloc, cg_free)` where the malloc
   wrapper takes `unsigned int` and returns `void *`.
4. **Callback list:** `sceShaccCgInitializeCallbackList(&cb, SCE_SHACCCG_TRIVIAL)`;
   `cb.openFile` returns a pointer to a static `SceShaccCgSourceFile { fileName, text,
   size }`; `cb.releaseFile` is a no-op. Reject unexpected include files.
5. **Compile options:** `sceShaccCgInitializeCompileOptions(&opts)` (log, do not fail on
   non-zero — LL-001); set `mainSourceFile`, `entryFunctionName = "main"`,
   `targetProfile = SCE_SHACCCG_PROFILE_VP | FP`, `locale = ENGLISH`, `useFx = 0`,
   `optimizationLevel = 3`, `useFastmath = 1`, `useFastint = 1`, `warningLevel = 3`.
6. **Compile:** `out = sceShaccCgCompileProgram(&opts, &cb, 0)`; log every
   `diagnostic` (level, line, message); copy `programData` to a 16-byte-aligned buffer
   before `sceShaccCgDestroyCompileOutput` (LL-003).
7. **Validate and cache:** run the same `sceGxmProgramCheck`/type/size checks, write
   the blob to the cache path (best effort), then register it with
   `sceGxmShaderPatcherRegisterProgram` and create the vertex/fragment program.
8. **Program creation:** bind attributes by name from the vertex GXP
   (`sceGxmProgramFindParameterByName` → `sceGxmProgramParameterGetResourceIndex`),
   create the fragment program with `SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4`,
   `SCE_GXM_MULTISAMPLE_NONE`, blend info (`NULL` for no blend / clear).

## Verify

- Log on first run: `shacccg: loaded ... version ...`, `shader <name>: compiled N
  bytes`, `shader <name>: cached ...`, `shaders: ready`.
- Log on second run: `shader <name>: cache hit ...` with no `shacccg` load line.
- `sceGxmProgramCheck` returns 0 and `sceGxmProgramGetType` matches the expected stage.

## Pitfalls

- `sceShaccCgInitializeCompileOptions` returns `0x3` on firmware 3.70 — not a failure.
- Forgetting `sceShaccCgSetDefaultAllocator` leaves the compiler without an allocator.
- Aligned-buffer bookkeeping must reserve space; writing at `ptr[-1]` of a naturally
  aligned `malloc` block corrupts the heap (LL-003).
- Do not load PIB for this: it also loads `libScePiglet.suprx` (GL), against D-001.

## Code

`tools/embed_shaders.py`, `src/platform/vita/v2d_vita_shader.c`,
`shaders/clear_v.cg`, `shaders/clear_f.cg`.
