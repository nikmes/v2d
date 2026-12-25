include_guard()

# v2d_add_vpk(target
#   TITLEID VITD00001
#   APP_NAME "My App"
#   VERSION 01.00
#   SCE_SYS /path/to/sce_sys)
function(v2d_add_vpk target)
    cmake_parse_arguments(V2D "" "TITLEID;APP_NAME;VERSION;SCE_SYS" "" ${ARGN})
    if(NOT V2D_TITLEID OR NOT V2D_APP_NAME OR NOT V2D_VERSION OR NOT V2D_SCE_SYS)
        message(FATAL_ERROR "v2d_add_vpk: TITLEID, APP_NAME, VERSION and SCE_SYS are required")
    endif()

    set(VITA_TITLEID "${V2D_TITLEID}" CACHE STRING "Title ID" FORCE)
    set(VITA_APP_NAME "${V2D_APP_NAME}" CACHE STRING "App name" FORCE)
    set(VITA_VERSION "${V2D_VERSION}" CACHE STRING "App version" FORCE)

    vita_create_self(${target}.self ${target})

    vita_create_vpk(${target}.vpk ${V2D_TITLEID} ${target}.self
        VERSION ${V2D_VERSION}
        NAME "${V2D_APP_NAME}"
        FILE ${V2D_SCE_SYS}/icon0.png sce_sys/icon0.png
        FILE ${V2D_SCE_SYS}/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
        FILE ${V2D_SCE_SYS}/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
        FILE ${V2D_SCE_SYS}/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
    )
endfunction()
