cmake_minimum_required(VERSION 3.20)

project(v2d VERSION 2.2.0 LANGUAGES C)

if(NOT DEFINED V2D_SOURCE_DIR)
    set(V2D_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE PATH "v2d source tree")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

option(V2D_BUILD_EXAMPLES "Build example programs" ON)
option(V2D_BUILD_TESTS "Build host tests" ON)
option(V2D_PROFILING "Enable built-in v2d profiling spans" OFF)
option(V2D_VITAGPROF "Build with vitagprof instrumentation (-pg, non-ASLR)" OFF)

if(VITA)
    include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
    add_compile_definitions(V2D_VITA=1)
    add_compile_options(
        -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb
        -O2 -g -ffunction-sections -fdata-sections
        -Wall -Wextra -Wno-unused-parameter
        -fsigned-char
    )
    add_link_options(-Wl,--gc-sections)
    # Reserve headroom for vita-elf-create's SCE metadata so the text segment
    # can grow past the first 64 KiB page without overlapping .data.
    add_link_options(-Wl,--defsym=__sce_headroom=0x1000)
    if(V2D_VITAGPROF)
        add_compile_definitions(V2D_VITAGPROF=1)
        add_compile_options(-pg)
        add_link_options(-pg)
        link_libraries(vitagprof)
    endif()
else()
    add_compile_options(-Wall -Wextra -Wno-unused-parameter -g)
endif()

execute_process(
    COMMAND git -C "${V2D_SOURCE_DIR}" rev-parse --short HEAD
    OUTPUT_VARIABLE V2D_GIT_REV
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT V2D_GIT_REV)
    set(V2D_GIT_REV "nogt")
endif()
string(TIMESTAMP V2D_BUILD_TIME "%Y%m%dT%H%M%SZ" UTC)
set(V2D_BUILD_ID "v2d-${V2D_GIT_REV}-${V2D_BUILD_TIME}")
add_compile_definitions(V2D_BUILD_ID="${V2D_BUILD_ID}")

if(VITA)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
endif()

add_subdirectory(src)

if(V2D_BUILD_EXAMPLES AND VITA)
    add_subdirectory(examples/hello_clear)
    add_subdirectory(examples/raylib_2d_gaps)
    add_subdirectory(examples/raylib_effects)
    add_subdirectory(examples/raylib_shaders)
    add_subdirectory(examples/raylib_audio_gaps)
    add_subdirectory(examples/raylib_core_gaps)
    add_subdirectory(examples/raylib_input_gaps)
    add_subdirectory(examples/hello_frame)
    add_subdirectory(examples/hello_pipeline)
    add_subdirectory(examples/shapes_basic_shapes)
    add_subdirectory(examples/shapes_camera_2d)
    add_subdirectory(examples/hello_scissor)
    add_subdirectory(examples/textures_basic)
    add_subdirectory(examples/textures_sprite_animation)
    add_subdirectory(examples/textures_npatch_drawing)
    add_subdirectory(examples/core_render_texture)
    add_subdirectory(examples/shapes_blend_modes)
    add_subdirectory(examples/text_spike)
    add_subdirectory(examples/text_simple)
    add_subdirectory(examples/text_font_loading)
    add_subdirectory(examples/text_unicode)
    add_subdirectory(examples/text_soak)
    add_subdirectory(examples/input_spike)
    add_subdirectory(examples/core_input_gamepad)
    add_subdirectory(examples/core_input_touch)
    add_subdirectory(examples/audio_spike)
    add_subdirectory(examples/audio_sound_loading)
    add_subdirectory(examples/audio_music_spike)
    add_subdirectory(examples/audio_music_stream)
    add_subdirectory(examples/audio_soak)
    add_subdirectory(examples/raylib_core_basic_window)
    add_subdirectory(examples/raylib_core_input_keys)
    add_subdirectory(examples/raylib_core_input_multitouch)
    add_subdirectory(examples/raylib_core_render_texture)
    add_subdirectory(examples/raylib_core_2d_camera_split_screen)
    add_subdirectory(examples/raylib_shapes_basic_shapes)
    add_subdirectory(examples/raylib_shapes_logo_raylib)
    add_subdirectory(examples/raylib_textures_logo_raylib)
    add_subdirectory(examples/raylib_text_format_text)
    add_subdirectory(examples/raylib_text_words_alignment)
    add_subdirectory(examples/raylib_audio_sound_loading)
    add_subdirectory(examples/raylib_audio_music_stream)
    add_subdirectory(examples/native_bunnymark)
    add_subdirectory(examples/native_atlas)
    add_subdirectory(examples/native_text_layout)
    add_subdirectory(examples/bench_suite)
    add_subdirectory(examples/stress_soak)
endif()

if(V2D_BUILD_TESTS AND NOT VITA)
    enable_testing()
    add_subdirectory(tests)
endif()
