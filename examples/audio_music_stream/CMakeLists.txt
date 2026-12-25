include(${CMAKE_SOURCE_DIR}/cmake/v2d_vita.cmake)
set(VITA_APP_NAME "v2d audio music stream" CACHE STRING "App name")
set(VITA_TITLEID "VITD00001" CACHE STRING "Title ID")
set(VITA_VERSION "01.00" CACHE STRING "App version")
add_executable(v2d_musicstream src/main.c)
target_link_libraries(v2d_musicstream PRIVATE v2d SceDisplay_stub SceGxm_stub SceShaccCg_stub
    SceLibKernel_stub SceSysmem_stub SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub)
v2d_add_vpk(v2d_musicstream TITLEID ${VITA_TITLEID} APP_NAME "v2d audio music stream" VERSION 01.00
    SCE_SYS ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys
    APP_FILES
        ${CMAKE_SOURCE_DIR}/tests/fixtures/music/tone48k_s16_mono.ogg assets/tone48k_s16_mono.ogg
        ${CMAKE_SOURCE_DIR}/tests/fixtures/music/tone48k_s16_mono.wav assets/tone48k_s16_mono.wav
        ${CMAKE_SOURCE_DIR}/tests/fixtures/music/tone44k_s16_stereo.mp3 assets/tone44k_s16_stereo.mp3
        ${CMAKE_SOURCE_DIR}/tests/fixtures/music/tone22k_s16_mono.qoa assets/tone22k_s16_mono.qoa
        ${CMAKE_SOURCE_DIR}/tests/fixtures/audio/short_click_48k_s16_mono.wav assets/click.wav)
