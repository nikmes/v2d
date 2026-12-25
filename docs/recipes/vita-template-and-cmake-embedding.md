# Recipe: PS Vita project template and embedding v2d with `add_subdirectory`

**When** letting another CMake project consume a library tree without installing it, or
shipping a starter template that builds a VPK from a fresh copy.

**Steps**

1. Make the library embedding-safe: replace every `${CMAKE_SOURCE_DIR}` inside the
   library with `${V2D_SOURCE_DIR}` (root `CMakeLists.txt`, `src/CMakeLists.txt`,
   `cmake/v2d_vita.cmake`, tests and examples) and define it once at the top:
   `if(NOT DEFINED V2D_SOURCE_DIR) set(V2D_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}"
   CACHE PATH "v2d source tree") endif()` (LL-052). `${CMAKE_SOURCE_DIR}` inside a
   subdirectory points at the embedding project, breaking include paths, generated
   font/shaders and git revision lookups.
2. Template layout (`templates/v2d_game/`): `CMakeLists.txt`, `src/main.c`, `sce_sys/`
   placeholder LiveArea assets, `README.md`. In the template:
   - `project(my_v2d_game ...)`, set `V2D_DIR` cache default `${CMAKE_CURRENT_LIST_DIR}/../v2d`;
   - force `V2D_BUILD_EXAMPLES OFF` and `V2D_BUILD_TESTS OFF` before
     `add_subdirectory("${V2D_DIR}" "${CMAKE_BINARY_DIR}/v2d")`;
   - set the Vita compile flags yourself (`-mcpu=cortex-a9 -mfpu=neon
     -mfloat-abi=hard -mthumb -O2 -g -ffunction-sections -fdata-sections`, signed char)
     and link flags (`--gc-sections`, `--defsym=__sce_headroom=0x1000`) — directory-scoped
     options inside the library do not propagate to parent targets;
   - include `${V2D_DIR}/cmake/v2d_vita.cmake` and link `v2d` + the stub libraries;
   - use one `GAME_TITLE_ID` (4 letters + 5 digits, e.g. `VDGA00001`) for both
     `v2d_add_vpk(TITLEID ...)` and `add_compile_definitions(V2D_VITA=1
     V2D_TITLE_ID="${GAME_TITLE_ID}")`. `V2D_TITLE_ID` is `#ifndef`-guarded in
     `v2d_vita_internal.h` and controls `v2d_user_dir()`/log path `ux0:data/<ID>`; if it
     disagrees with the VPK title the deploy script cannot fetch the log.
3. Verify from a fresh copy:
   ```sh
   rm -rf /tmp/tpl && cp -r templates/v2d_game /tmp/tpl && cd /tmp/tpl
   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
         -DV2D_DIR=/home/psvita/vita-work/v2d
   cmake --build build
   python3 /home/psvita/vita-work/v2d/scripts/check_vpk.py build/my_game.vpk
   ```
   Expect exit 0, VPK present, `0 error(s), 0 warning(s)`.
4. Deploy the template VPK with its own title ID:
   `BUILD_DIR=/tmp/tpl/build ./scripts/deploy.sh install --no-build --log-wait=13
   --vpk /tmp/tpl/build/my_game.vpk` (deploy reads `VITA_TITLEID` from that
   `CMakeCache.txt`).

**Verify** — fresh-copy build succeeds without touching v2d; `check_vpk.py` 0 errors/0
warnings; hardware log `InitWindow ... ready`, `CloseWindow: frames=600 ... avg=60.07 fps`,
`shutdown: complete`.

**Pitfalls** — `V2DT00001` is not 4 letters + 5 digits (check_vpk warns); `V2D_TITLE_ID`
must match the VPK title or the log/data path differs; a `MAIN` app using `add_subdirectory`
still needs `$VITASDK/share/vita.cmake` included in the template for `vita_create_vpk`.
