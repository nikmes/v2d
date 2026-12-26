cmake_minimum_required(VERSION 3.20)
project(my_v2d_game VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

set(V2D_DIR "${CMAKE_CURRENT_LIST_DIR}/../v2d" CACHE PATH "Path to the v2d source tree")
set(V2D_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(V2D_BUILD_TESTS OFF CACHE BOOL "" FORCE)

set(GAME_TITLE_ID "VDGA00001" CACHE STRING "9-character title ID (4 letters + 5 digits)")
option(GAME_PROFILING "Enable v2d profiling spans and HUD (rebuilds v2d with V2D_PROFILING=ON)" OFF)
if(GAME_PROFILING)
    set(V2D_PROFILING ON CACHE BOOL "Enable built-in v2d profiling spans" FORCE)
endif()

if(VITA)
    include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
    add_compile_definitions(V2D_VITA=1 V2D_TITLE_ID="${GAME_TITLE_ID}")
    add_compile_options(
        -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb
        -O2 -g -ffunction-sections -fdata-sections
        -Wall -Wextra -Wno-unused-parameter
        -fsigned-char
    )
    add_link_options(-Wl,--gc-sections)
    add_link_options(-Wl,--defsym=__sce_headroom=0x1000)
endif()

add_subdirectory("${V2D_DIR}" "${CMAKE_BINARY_DIR}/v2d")

add_executable(my_game src/main.c)
if(GAME_PROFILING)
    target_compile_definitions(my_game PRIVATE GAME_PROFILING=1)
endif()
target_link_libraries(my_game PRIVATE v2d SceDisplay_stub SceGxm_stub SceShaccCg_stub
    SceLibKernel_stub SceSysmem_stub SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub)

if(VITA)
    include("${V2D_DIR}/cmake/v2d_vita.cmake")
    v2d_add_vpk(my_game
        TITLEID ${GAME_TITLE_ID}
        APP_NAME "my v2d game"
        VERSION 01.00
        SCE_SYS ${CMAKE_CURRENT_LIST_DIR}/sce_sys)
endif()
