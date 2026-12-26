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
    core/v2d_shader.c
    core/v2d_shapes.c
    core/v2d_sprites.c
    core/v2d_image.c
    core/v2d_texload.c
    core/v2d_pool.c
    core/v2d_stbtt.c
    core/v2d_stbrp.c
    core/v2d_font.c
    core/v2d_font_ext.c
    core/v2d_font_image.c
    core/v2d_text.c
    core/v2d_input.c
    core/v2d_drwav.c
    core/v2d_mixer.c
    core/v2d_audio.c
    core/v2d_audio_wave.c
    core/v2d_stbvorbis.c
    core/v2d_drmp3.c
    core/v2d_decoder.c
    core/v2d_collision.c
    core/v2d_shapes_ext.c
    core/v2d_color_ext.c
    core/v2d_mem.c
    core/v2d_text_helpers.c
    core/v2d_data_utils.c
    core/v2d_file_utils.c
    core/v2d_gestures.c
    core/v2d_clipboard.c
    core/v2d_profiling.c
    core/v2d_profiling_hud.c
    core/v2d_image_ops.c
    core/v2d_image_draw.c
    core/v2d_image_ext.c
    core/v2d_cubemap.c
    core/v2d_error.c
    core/v2d_atlas.c
)

set_source_files_properties(core/v2d_drmp3.c PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")

set(V2D_GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(V2D_FONT_C ${V2D_GEN_DIR}/v2d_builtin_font.c)
set(V2D_FONT_H ${V2D_GEN_DIR}/v2d_builtin_font.h)
add_custom_command(
    OUTPUT ${V2D_FONT_C} ${V2D_FONT_H}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${V2D_GEN_DIR}
    COMMAND ${Python3_EXECUTABLE} ${V2D_SOURCE_DIR}/tools/embed_blob.py
            --input ${V2D_SOURCE_DIR}/third_party/fonts/DejaVuSans-subset.ttf
            --out ${V2D_FONT_C} --header ${V2D_FONT_H} --symbol v2d_default_font_ttf
    DEPENDS ${V2D_SOURCE_DIR}/tools/embed_blob.py
            ${V2D_SOURCE_DIR}/third_party/fonts/DejaVuSans-subset.ttf
    VERBATIM
)
target_sources(v2d PRIVATE ${V2D_FONT_C})

target_include_directories(v2d PUBLIC
    ${V2D_SOURCE_DIR}/include
    PRIVATE
    ${V2D_SOURCE_DIR}/src
    ${V2D_SOURCE_DIR}/src/core
    ${V2D_SOURCE_DIR}/third_party/stb
    ${V2D_SOURCE_DIR}/third_party/dr_wav
    ${V2D_SOURCE_DIR}/third_party/dr_mp3
    ${V2D_SOURCE_DIR}/third_party/qoa
    ${V2D_SOURCE_DIR}/third_party/sdefl
    ${V2D_GEN_DIR}
)
if(V2D_PROFILING)
    target_compile_definitions(v2d PUBLIC V2D_PROFILING=1)
endif()
target_link_libraries(v2d PUBLIC m)

if(VITA)
    set(V2D_SHADERS_C ${V2D_GEN_DIR}/v2d_builtin_shaders.c)
    set(V2D_SHADERS_H ${V2D_GEN_DIR}/v2d_builtin_shaders.h)
    set(V2D_CG_FILES
        ${V2D_SOURCE_DIR}/shaders/clear_v.cg
        ${V2D_SOURCE_DIR}/shaders/clear_f.cg
        ${V2D_SOURCE_DIR}/shaders/quad_v.cg
        ${V2D_SOURCE_DIR}/shaders/solid_f.cg
        ${V2D_SOURCE_DIR}/shaders/rgba_f.cg
        ${V2D_SOURCE_DIR}/shaders/mask_f.cg
        ${V2D_SOURCE_DIR}/shaders/effect_f.cg
        ${V2D_SOURCE_DIR}/shaders/transition_f.cg
        ${V2D_SOURCE_DIR}/shaders/grade_f.cg
    )
    add_custom_command(
        OUTPUT ${V2D_SHADERS_C} ${V2D_SHADERS_H}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${V2D_GEN_DIR}
        COMMAND ${Python3_EXECUTABLE} ${V2D_SOURCE_DIR}/tools/embed_shaders.py
                --out ${V2D_SHADERS_C} --header ${V2D_SHADERS_H}
                --dir ${V2D_SOURCE_DIR}/shaders clear_v.cg clear_f.cg quad_v.cg solid_f.cg rgba_f.cg mask_f.cg effect_f.cg transition_f.cg grade_f.cg
        DEPENDS ${V2D_SOURCE_DIR}/tools/embed_shaders.py ${V2D_CG_FILES}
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
        platform/vita/v2d_vita_stats.c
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
        ${V2D_SOURCE_DIR}/src/platform/vita
        ${V2D_SOURCE_DIR}/src/gfx/vita
    )
    target_link_libraries(v2d PUBLIC SceCtrl_stub SceTouch_stub SceAudio_stub)
endif()
