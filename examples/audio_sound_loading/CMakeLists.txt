include(${CMAKE_SOURCE_DIR}/cmake/v2d_vita.cmake)
set(VITA_APP_NAME "v2d audio sound loading" CACHE STRING "App name")
set(VITA_TITLEID "VITD00001" CACHE STRING "Title ID")
set(VITA_VERSION "01.00" CACHE STRING "App version")
add_executable(v2d_audioload src/main.c)
target_link_libraries(v2d_audioload PRIVATE v2d SceDisplay_stub SceGxm_stub SceShaccCg_stub
    SceLibKernel_stub SceSysmem_stub SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub)
v2d_add_vpk(v2d_audioload TITLEID ${VITA_TITLEID} APP_NAME "v2d audio sound loading" VERSION 01.00
    SCE_SYS ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys
    APP_FILES
        ${CMAKE_SOURCE_DIR}/tests/fixtures/audio/sine440_48k_s16_stereo_0.25s.wav assets/sine440.wav
        ${CMAKE_SOURCE_DIR}/tests/fixtures/audio/sine660_22050_s16_mono_0.5s.wav assets/sine660.wav
        ${CMAKE_SOURCE_DIR}/tests/fixtures/audio/short_click_48k_s16_mono.wav assets/click.wav)
