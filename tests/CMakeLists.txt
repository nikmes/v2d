function(v2d_add_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE v2d)
    target_include_directories(${name} PRIVATE ${V2D_SOURCE_DIR}/src/core)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

v2d_add_test(test_version test_version.c)
v2d_add_test(test_frame_sync test_frame_sync.c)
v2d_add_test(test_defer test_defer.c)
v2d_add_test(test_time test_time.c)
v2d_add_test(test_path test_path.c)
v2d_add_test(test_lifecycle test_lifecycle.c)
v2d_add_test(test_log test_log.c)
v2d_add_test(test_vertex test_vertex.c)
v2d_add_test(test_ring test_ring.c)
v2d_add_test(test_batch test_batch.c)
v2d_add_test(test_batch_fast test_batch_fast.c)
v2d_add_test(test_math_color test_math_color.c)
v2d_add_test(test_shapes test_shapes.c)
v2d_add_test(test_sprites test_sprites.c)
v2d_add_test(test_blend test_blend.c)
v2d_add_test(test_texture test_texture.c)
v2d_add_test(test_font test_font.c)
v2d_add_test(test_text test_text.c)
v2d_add_test(test_input test_input.c)
v2d_add_test(test_audio test_audio.c)
target_include_directories(test_audio PRIVATE ${V2D_SOURCE_DIR}/third_party/dr_wav)
target_compile_definitions(test_audio PRIVATE V2D_FIXTURE_DIR="${V2D_SOURCE_DIR}/tests/fixtures")
target_link_options(test_audio PRIVATE
    -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free)
v2d_add_test(test_music test_music.c)
target_compile_definitions(test_music PRIVATE V2D_FIXTURE_DIR="${V2D_SOURCE_DIR}/tests/fixtures")
target_link_options(test_music PRIVATE
    -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free)
target_include_directories(test_font PRIVATE
    ${CMAKE_BINARY_DIR}/src/generated
    ${V2D_SOURCE_DIR}/third_party/stb)
target_include_directories(test_text PRIVATE ${CMAKE_BINARY_DIR}/src/generated)

add_executable(test_image test_image.c)
target_link_libraries(test_image PRIVATE v2d)
target_include_directories(test_image PRIVATE ${V2D_SOURCE_DIR}/src/core)
target_compile_definitions(test_image PRIVATE V2D_FIXTURE_DIR="${V2D_SOURCE_DIR}/tests/fixtures")
add_test(NAME test_image COMMAND test_image)

add_executable(test_gxm_mock
    test_gxm_mock.c
    gxm_mock/gxm_mock.c
    ${V2D_SOURCE_DIR}/src/gfx/vita/v2d_gfx_program.c
    ${V2D_SOURCE_DIR}/src/gfx/vita/v2d_gfx_state.c
    ${V2D_SOURCE_DIR}/src/gfx/vita/v2d_gfx_submit.c
    ${V2D_SOURCE_DIR}/src/gfx/vita/v2d_gfx_texture.c
    ${V2D_SOURCE_DIR}/src/gfx/vita/v2d_gfx_rt.c
    ${V2D_SOURCE_DIR}/src/gfx/vita/v2d_gfx_scene.c
)
target_link_libraries(test_gxm_mock PRIVATE v2d)
target_include_directories(test_gxm_mock PRIVATE
    ${V2D_SOURCE_DIR}/tests/gxm_mock/include
    ${V2D_SOURCE_DIR}/src
    ${V2D_SOURCE_DIR}/src/core
    ${V2D_SOURCE_DIR}/src/gfx/vita
    ${V2D_SOURCE_DIR}/tests/gxm_mock
)
target_compile_definitions(test_gxm_mock PRIVATE V2D_GXM_MOCK=1)
add_test(NAME test_gxm_mock COMMAND test_gxm_mock)

v2d_add_test(test_collision test_collision.c)
v2d_add_test(test_helpers test_helpers.c)
v2d_add_test(test_image_ops test_image_ops.c)
v2d_add_test(test_2d_gaps test_2d_gaps.c)
target_include_directories(test_2d_gaps PRIVATE ${CMAKE_BINARY_DIR}/src/generated)
target_compile_definitions(test_2d_gaps PRIVATE V2D_FIXTURE_DIR="${V2D_SOURCE_DIR}/tests/fixtures")

v2d_add_test(test_core_gaps test_core_gaps.c)
v2d_add_test(test_input_extras test_input_extras.c)
v2d_add_test(test_profiling test_profiling.c)
v2d_add_test(test_effect test_effect.c)
v2d_add_test(test_transition test_transition.c)
v2d_add_test(test_grade test_grade.c)
v2d_add_test(test_shader test_shader.c)

v2d_add_test(test_frame_alloc test_frame_alloc.c)
target_link_options(test_frame_alloc PRIVATE
    -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free)
