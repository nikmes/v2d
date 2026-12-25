include(${CMAKE_SOURCE_DIR}/cmake/v2d_vita.cmake)

add_executable(v2d_scissor
    src/main.c
)

target_link_libraries(v2d_scissor PRIVATE
    v2d
    SceDisplay_stub
    SceGxm_stub
    SceShaccCg_stub
    SceLibKernel_stub
    SceSysmem_stub
    SceIofilemgr_stub
    ScePower_stub
)

v2d_add_vpk(v2d_scissor
    TITLEID VITD00001
    APP_NAME "v2d hello scissor"
    VERSION 01.00
    SCE_SYS ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys
)
