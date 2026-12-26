include(${V2D_SOURCE_DIR}/cmake/v2d_vita.cmake)
set(VITA_APP_NAME "v2d raylib_shaders" CACHE STRING "App name")
set(VITA_TITLEID "VITD00001" CACHE STRING "Title ID")
set(VITA_VERSION "01.00" CACHE STRING "App version")
option(V2D_SHADERS_ONLY "Run only the shader probes (focused hardware test)" ON)
add_executable(v2d_shaders src/main.c)
if(V2D_SHADERS_ONLY)
    target_compile_definitions(v2d_shaders PRIVATE SHADERS_PROBES_ONLY=1)
endif()
target_link_libraries(v2d_shaders PRIVATE v2d SceDisplay_stub SceGxm_stub SceShaccCg_stub
    SceLibKernel_stub SceSysmem_stub SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub)
v2d_add_vpk(v2d_shaders TITLEID ${VITA_TITLEID} APP_NAME "v2d raylib_shaders" VERSION 01.00
    SCE_SYS ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys)
