include(${CMAKE_SOURCE_DIR}/cmake/v2d_vita.cmake)
set(VITA_APP_NAME "v2d audio music spike" CACHE STRING "App name")
set(VITA_TITLEID "VITD00001" CACHE STRING "Title ID")
set(VITA_VERSION "01.00" CACHE STRING "App version")
add_executable(v2d_musicspike src/main.c)
target_include_directories(v2d_musicspike PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(v2d_musicspike PRIVATE v2d SceDisplay_stub SceGxm_stub SceShaccCg_stub
    SceLibKernel_stub SceSysmem_stub SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub)
v2d_add_vpk(v2d_musicspike TITLEID ${VITA_TITLEID} APP_NAME "v2d audio music spike" VERSION 01.00
    SCE_SYS ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys
    APP_FILES
        ${CMAKE_SOURCE_DIR}/tests/fixtures/music/tone48k_s16_mono.wav assets/tone48k_s16_mono.wav
        ${CMAKE_SOURCE_DIR}/tests/fixtures/music/tone48k_s16_mono.ogg assets/tone48k_s16_mono.ogg
        ${CMAKE_SOURCE_DIR}/tests/fixtures/music/tone48k_s16_mono.mp3 assets/tone48k_s16_mono.mp3
        ${CMAKE_SOURCE_DIR}/tests/fixtures/music/tone48k_s16_mono.qoa assets/tone48k_s16_mono.qoa)
