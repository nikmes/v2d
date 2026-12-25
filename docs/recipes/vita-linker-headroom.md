# Recipe — Vita link headroom for text > 64 KiB (`__sce_headroom`)

**When:** `vita-elf-create` fails with
`Cannot allocate N bytes for SCE data at end of segment 0; segment 1 overlaps`
after your executable's `.text`/`.rodata` grows past ~62 KiB.

## Cause

The VitaSDK linker script `arm-vita-eabi/lib/ldscripts/armvita.x` places the RW data
segment after `DATA_SEGMENT_ALIGN (0x10000, 0x10000)` (plus optional `__sce_headroom`)
and `. = ALIGN(0x10000)`. With `__sce_headroom` undefined, `.data` starts at the next
64 KiB page (0x81010000) right after the text segment. `vita-elf-create` appends SCE
metadata (~2 KiB) at the end of the text segment; if text+metadata crosses that 64 KiB
boundary, the segments overlap.

## Fix

Add a headroom symbol to the Vita link options (root `CMakeLists.txt` in v2d):

```cmake
if(VITA)
    add_link_options(-Wl,--defsym=__sce_headroom=0x1000)
endif()
```

The script does `. += DEFINED(__sce_headroom) ? __sce_headroom : 0; . = ALIGN(0x10000);`
so `.data` moves to the next 64 KiB page (0x81020000) and text can grow to ~128 KiB.
Increase the symbol (e.g. 0x2000) if the text segment nears 128 KiB.

## Verify

```sh
readelf -l build/vita/examples/<app>/<exe> | grep LOAD
# LOAD ... 0x001000 0x81000000 ... R E
# LOAD ... 0x011000 0x81020000 ... RW
python3 scripts/check_vpk.py build/vita/examples/<app>/<app>.vpk
```

**Evidence:** `core_render_texture` failed with 1972 bytes needed; after the flag the
RW LOAD moved to 0x81020000 and the VPK ran 600 frames at 59.76 fps (LL-033).
