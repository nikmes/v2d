add_library(v2d STATIC
    v2d_version.c
    core/v2d_frame_sync.c
    core/v2d_defer.c
    core/v2d_time.c
    core/v2d_path.c
    core/v2d_lifecycle.c
    core/v2d_log.c
    core/v2d_vertex.c
    core/v2d_ring.c
    core/v2d_batch.c
    core/v2d_math.c
    core/v2d_color.c
    core/v2d_camera.c
    core/v2d_draw.c
    core/v2d_shapes.c
    core/v2d_sprites.c
    core/v2d_image.c
    core/v2d_texload.c
    core/v2d_pool.c
    core/v2d_stbtt.c
    core/v2d_font.c
    core/v2d_text.c
    core/v2d_input.c
    core/v2d_drwav.c
    core/v2d_mixer.c
    core/v2d_audio.c
    core/v2d_stbvorbis.c
    core/v2d_drmp3.c
    core/v2d_decoder.c
)

set_source_files_properties(core/v2d_drmp3.c PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")

set(V2D_GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(V2D_FONT_C ${V2D_GEN_DIR}/v2d_builtin_font.c)
set(V2D_FONT_H ${V2D_GEN_DIR}/v2d_builtin_font.h)
add_custom_command(
    OUTPUT ${V2D_FONT_C} ${V2D_FONT_H}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${V2D_GEN_DIR}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_blob.py
            --input ${CMAKE_SOURCE_DIR}/third_party/fonts/DejaVuSans-subset.ttf
            --out ${V2D_FONT_C} --header ${V2D_FONT_H} --symbol v2d_default_font_ttf
    DEPENDS ${CMAKE_SOURCE_DIR}/tools/embed_blob.py
            ${CMAKE_SOURCE_DIR}/third_party/fonts/DejaVuSans-subset.ttf
    VERBATIM
)
target_sources(v2d PRIVATE ${V2D_FONT_C})

target_include_directories(v2d PUBLIC
    ${CMAKE_SOURCE_DIR}/include
    PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/core
    ${CMAKE_SOURCE_DIR}/third_party/stb
    ${CMAKE_SOURCE_DIR}/third_party/dr_wav
    ${CMAKE_SOURCE_DIR}/third_party/dr_mp3
    ${CMAKE_SOURCE_DIR}/third_party/qoa
    ${V2D_GEN_DIR}
)
target_link_libraries(v2d PUBLIC m)

if(VITA)
    set(V2D_SHADERS_C ${V2D_GEN_DIR}/v2d_builtin_shaders.c)
    set(V2D_SHADERS_H ${V2D_GEN_DIR}/v2d_builtin_shaders.h)
    set(V2D_CG_FILES
        ${CMAKE_SOURCE_DIR}/shaders/clear_v.cg
        ${CMAKE_SOURCE_DIR}/shaders/clear_f.cg
        ${CMAKE_SOURCE_DIR}/shaders/quad_v.cg
        ${CMAKE_SOURCE_DIR}/shaders/solid_f.cg
        ${CMAKE_SOURCE_DIR}/shaders/rgba_f.cg
        ${CMAKE_SOURCE_DIR}/shaders/mask_f.cg
    )
    add_custom_command(
        OUTPUT ${V2D_SHADERS_C} ${V2D_SHADERS_H}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${V2D_GEN_DIR}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py
                --out ${V2D_SHADERS_C} --header ${V2D_SHADERS_H}
                --dir ${CMAKE_SOURCE_DIR}/shaders clear_v.cg clear_f.cg quad_v.cg solid_f.cg rgba_f.cg mask_f.cg
        DEPENDS ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py ${V2D_CG_FILES}
        VERBATIM
    )
    target_sources(v2d PRIVATE
        platform/vita/v2d_vita_log.c
        platform/vita/v2d_vita_file.c
        platform/vita/v2d_vita_runtime.c
        platform/vita/v2d_vita_gxm.c
        platform/vita/v2d_vita_shader.c
        platform/vita/v2d_vita_window.c
        platform/vita/v2d_vita_texture.c
        platform/vita/v2d_vita_rt.c
        platform/vita/v2d_vita_text.c
        platform/vita/v2d_vita_input.c
        platform/vita/v2d_vita_audio.c
        gfx/vita/v2d_gfx_program.c
        gfx/vita/v2d_gfx_state.c
        gfx/vita/v2d_gfx_submit.c
        gfx/vita/v2d_gfx_texture.c
        gfx/vita/v2d_gfx_rt.c
        gfx/vita/v2d_gfx_scene.c
        ${V2D_SHADERS_C}
    )
    target_include_directories(v2d PRIVATE
        ${V2D_GEN_DIR}
        ${CMAKE_SOURCE_DIR}/src/platform/vita
        ${CMAKE_SOURCE_DIR}/src/gfx/vita
    )
    target_link_libraries(v2d PUBLIC SceCtrl_stub SceTouch_stub SceAudio_stub)
endif()
