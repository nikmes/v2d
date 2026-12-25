include(${CMAKE_SOURCE_DIR}/cmake/v2d_vita.cmake)

set(VITA_APP_NAME "v2d text soak" CACHE STRING "App name")
set(VITA_TITLEID "VITD00001" CACHE STRING "Title ID")
set(VITA_VERSION "01.00" CACHE STRING "App version")

add_executable(v2d_textsoak src/main.c)
target_include_directories(v2d_textsoak PRIVATE
    ${CMAKE_SOURCE_DIR}/src/core
    ${CMAKE_SOURCE_DIR}/src/gfx/vita)
target_link_libraries(v2d_textsoak PRIVATE
    v2d SceDisplay_stub SceGxm_stub SceShaccCg_stub SceLibKernel_stub
    SceSysmem_stub SceIofilemgr_stub ScePower_stub)
v2d_add_vpk(v2d_textsoak
    TITLEID ${VITA_TITLEID} APP_NAME "v2d text soak" VERSION 01.00
    SCE_SYS ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys
    APP_FILES
        ${CMAKE_SOURCE_DIR}/third_party/fonts/DejaVuSans-subset.ttf assets/DejaVuSans-subset.ttf)
