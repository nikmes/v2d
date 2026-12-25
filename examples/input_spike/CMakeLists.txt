include(${CMAKE_SOURCE_DIR}/cmake/v2d_vita.cmake)
set(VITA_APP_NAME "v2d input spike" CACHE STRING "App name")
set(VITA_TITLEID "VITD00001" CACHE STRING "Title ID")
set(VITA_VERSION "01.00" CACHE STRING "App version")
add_executable(v2d_inputspike src/main.c)
target_link_libraries(v2d_inputspike PRIVATE v2d SceDisplay_stub SceGxm_stub SceShaccCg_stub
    SceLibKernel_stub SceSysmem_stub SceIofilemgr_stub ScePower_stub SceCtrl_stub SceTouch_stub)
target_include_directories(v2d_inputspike PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
v2d_add_vpk(v2d_inputspike TITLEID ${VITA_TITLEID} APP_NAME "v2d input spike" VERSION 01.00
    SCE_SYS ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys)
