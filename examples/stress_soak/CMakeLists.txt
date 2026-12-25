include(${V2D_SOURCE_DIR}/cmake/v2d_vita.cmake)
set(VITA_APP_NAME "v2d stress soak" CACHE STRING "App name")
set(VITA_TITLEID "VITD00001" CACHE STRING "Title ID")
set(VITA_VERSION "01.00" CACHE STRING "App version")
add_executable(v2d_stresssoak src/main.c)
target_link_libraries(v2d_stresssoak PRIVATE v2d SceDisplay_stub SceGxm_stub SceShaccCg_stub
    SceLibKernel_stub SceSysmem_stub SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub)
v2d_add_vpk(v2d_stresssoak TITLEID ${VITA_TITLEID} APP_NAME "v2d stress soak" VERSION 01.00
    SCE_SYS ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys
    APP_FILES
        ${V2D_SOURCE_DIR}/examples/native_bunnymark/assets/bunny.png assets/bunny.png
        ${V2D_SOURCE_DIR}/third_party/fonts/DejaVuSans-subset.ttf assets/font.ttf)
