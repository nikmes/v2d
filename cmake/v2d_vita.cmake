include_guard()

# v2d_add_vpk(target
#   TITLEID VITD00001
#   APP_NAME "My App"
#   VERSION 01.00
#   SCE_SYS /path/to/sce_sys
#   APP_FILES src1 dest1 src2 dest2 ...)   # arbitrary app0: files
function(v2d_add_vpk target)
    cmake_parse_arguments(V2D "" "TITLEID;APP_NAME;VERSION;SCE_SYS" "APP_FILES" ${ARGN})
    if(NOT V2D_TITLEID OR NOT V2D_APP_NAME OR NOT V2D_VERSION OR NOT V2D_SCE_SYS)
        message(FATAL_ERROR "v2d_add_vpk: TITLEID, APP_NAME, VERSION and SCE_SYS are required")
    endif()

    set(VITA_TITLEID "${V2D_TITLEID}" CACHE STRING "Title ID" FORCE)
    set(VITA_APP_NAME "${V2D_APP_NAME}" CACHE STRING "App name" FORCE)
    set(VITA_VERSION "${V2D_VERSION}" CACHE STRING "App version" FORCE)

    set(_v2d_self_opts)
    if(V2D_VITAGPROF)
        list(APPEND _v2d_self_opts NOASLR)
    endif()
    vita_create_self(${target}.self ${target} ${_v2d_self_opts})

    set(_v2d_app_file_args)
    if(V2D_APP_FILES)
        list(LENGTH V2D_APP_FILES _v2d_n)
        math(EXPR _v2d_pairs "${_v2d_n} / 2")
        set(_i 0)
        while(_i LESS ${_v2d_pairs})
            math(EXPR _idx "${_i} * 2")
            math(EXPR _idx2 "${_idx} + 1")
            list(GET V2D_APP_FILES ${_idx} _src)
            list(GET V2D_APP_FILES ${_idx2} _dst)
            if(NOT EXISTS "${_src}")
                message(FATAL_ERROR "v2d_add_vpk: APP_FILES source not found: ${_src}")
            endif()
            list(APPEND _v2d_app_file_args FILE ${_src} ${_dst})
            math(EXPR _i "${_i} + 1")
        endwhile()
    endif()

    vita_create_vpk(${target}.vpk ${V2D_TITLEID} ${target}.self
        VERSION ${V2D_VERSION}
        NAME "${V2D_APP_NAME}"
        FILE ${V2D_SCE_SYS}/icon0.png sce_sys/icon0.png
        FILE ${V2D_SCE_SYS}/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
        FILE ${V2D_SCE_SYS}/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
        FILE ${V2D_SCE_SYS}/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
        ${_v2d_app_file_args}
    )
endfunction()
