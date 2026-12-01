set(RMLUI_BGFX_RMLUI_SOURCE_DIR "" CACHE PATH "Path to an upstream RmlUi source checkout used to build samples")
set(RMLUI_BGFX_SAMPLE_SHADER_VARIANTS "" CACHE STRING "Semicolon-separated bgfx shader variants to compile for samples")

if(NOT RMLUI_BGFX_RMLUI_SOURCE_DIR OR NOT EXISTS "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "RMLUI_BGFX_BUILD_SAMPLES requires RMLUI_BGFX_RMLUI_SOURCE_DIR to point at an upstream RmlUi source checkout")
endif()

get_filename_component(RMLUI_BGFX_RMLUI_SOURCE_DIR "${RMLUI_BGFX_RMLUI_SOURCE_DIR}" ABSOLUTE)

find_package(SDL3 CONFIG REQUIRED)
find_package(SDL3_image CONFIG REQUIRED)
find_package(RapidJSON CONFIG REQUIRED)
find_package(Freetype REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
find_package(Lua REQUIRED)
if(NOT TARGET RmlUi::External::Lua)
    add_library(rmlui_bgfx_external_lua INTERFACE)
    target_include_directories(rmlui_bgfx_external_lua INTERFACE ${LUA_INCLUDE_DIR})
    target_link_libraries(rmlui_bgfx_external_lua INTERFACE ${LUA_LIBRARIES})
    add_library(RmlUi::External::Lua ALIAS rmlui_bgfx_external_lua)
endif()

if(NOT TARGET rmlui_core)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(RMLUI_SAMPLES OFF CACHE BOOL "" FORCE)
    set(RMLUI_TESTS OFF CACHE BOOL "" FORCE)
    set(RMLUI_LUA_BINDINGS ON CACHE BOOL "" FORCE)
    set(RMLUI_LUA_BINDINGS_LIBRARY "lua" CACHE STRING "" FORCE)
    set(RMLUI_LOTTIE_PLUGIN ON CACHE BOOL "" FORCE)
    set(RMLUI_SVG_PLUGIN ON CACHE BOOL "" FORCE)
    set(RMLUI_HARFBUZZ_SAMPLE ON CACHE BOOL "" FORCE)
    set(RMLUI_BACKEND "auto" CACHE STRING "" FORCE)
    add_subdirectory("${RMLUI_BGFX_RMLUI_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/rmlui-source" EXCLUDE_FROM_ALL)
endif()

if(NOT RMLUI_BGFX_SAMPLE_SHADER_VARIANTS)
    rmlui_bgfx_default_shader_variants(_sample_variants)
else()
    set(_sample_variants ${RMLUI_BGFX_SAMPLE_SHADER_VARIANTS})
endif()
list(GET _sample_variants 0 _sample_runtime_variant)

rmlui_bgfx_find_shader_tools(
    REQUIRED
    OUT_SHADERC _shaderc
    OUT_BGFX_INCLUDE _bgfx_shader_include
)
set(_sample_shader_output_root "${CMAKE_CURRENT_BINARY_DIR}/runtime-assets")
rmlui_bgfx_add_shader_target(
    TARGET rmlui_bgfx_sample_shaders
    SHADERC "${_shaderc}"
    SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../shaders/bgfx"
    OUTPUT_ROOT "${_sample_shader_output_root}"
    BGFX_INCLUDE_DIR "${_bgfx_shader_include}"
    VARIANTS ${_sample_variants}
)
set(_sample_shader_runtime_dir "${_sample_shader_output_root}/shaders/bgfx/${_sample_runtime_variant}")

add_library(rmlui_backend_SDL_BGFX INTERFACE)
target_sources(rmlui_backend_SDL_BGFX INTERFACE
    "${CMAKE_CURRENT_LIST_DIR}/RmlUi_Backend_SDL_BGFX.cpp"
    "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Platform_SDL.cpp"
    "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Backend.h"
    "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Platform_SDL.h"
)
target_include_directories(rmlui_backend_SDL_BGFX INTERFACE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends"
)
target_compile_definitions(rmlui_backend_SDL_BGFX INTERFACE
    RMLUI_SDL_VERSION_MAJOR=3
    RMLUI_BGFX_SAMPLE_SHADER_DIR="${_sample_shader_runtime_dir}"
)
target_link_libraries(rmlui_backend_SDL_BGFX INTERFACE
    rmlui_bgfx::rmlui_bgfx
    SDL3::SDL3
)

include("${RMLUI_BGFX_RMLUI_SOURCE_DIR}/CMake/DependenciesForShell.cmake")

set(_saved_project_source_dir "${PROJECT_SOURCE_DIR}")
set(PROJECT_SOURCE_DIR "${RMLUI_BGFX_RMLUI_SOURCE_DIR}")
set(RMLUI_BACKEND "SDL_BGFX")
set(RMLUI_FONT_ENGINE_ENABLED TRUE)
set(RMLUI_SAMPLE_PREFIX "rmlui_bgfx_sample_")
set(RMLUI_TUTORIAL_PREFIX "rmlui_bgfx_tutorial_")
set(RMLUI_SHELL ON)
set(RMLUI_SAMPLES ON)

add_subdirectory("${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/shell" "${CMAKE_CURRENT_BINARY_DIR}/shell")
add_subdirectory("${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/basic" "${CMAKE_CURRENT_BINARY_DIR}/basic")

if(RMLUI_FONT_ENGINE_ENABLED)
    add_subdirectory("${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/invaders" "${CMAKE_CURRENT_BINARY_DIR}/invaders")
    add_subdirectory("${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/tutorial" "${CMAKE_CURRENT_BINARY_DIR}/tutorial")
endif()
if(RMLUI_FONT_ENGINE_ENABLED AND RMLUI_LUA_BINDINGS)
    add_subdirectory("${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/lua_invaders" "${CMAKE_CURRENT_BINARY_DIR}/lua_invaders")
endif()

if(RMLUI_FONT_ENGINE_ENABLED AND NOT TARGET rmlui_bgfx_sample_effects)
    add_executable(rmlui_bgfx_sample_effects WIN32
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/basic/effects/src/main.cpp"
    )
    set_common_target_options(rmlui_bgfx_sample_effects)
    target_link_libraries(rmlui_bgfx_sample_effects PRIVATE rmlui_shell)
endif()

if(RMLUI_FONT_ENGINE_ENABLED AND NOT TARGET rmlui_bgfx_sample_effects_probe)
    add_executable(rmlui_bgfx_sample_effects_probe WIN32
        "${CMAKE_CURRENT_LIST_DIR}/effects_probe/src/main.cpp"
    )
    set_common_target_options(rmlui_bgfx_sample_effects_probe)
    target_compile_definitions(rmlui_bgfx_sample_effects_probe PRIVATE
        RMLUI_BGFX_EFFECTS_PROBE_DATA_DIR="${CMAKE_CURRENT_LIST_DIR}/effects_probe/data"
    )
    target_link_libraries(rmlui_bgfx_sample_effects_probe PRIVATE rmlui_shell)
endif()

if(RMLUI_FONT_ENGINE_ENABLED AND NOT TARGET rmlui_bgfx_sample_effects_probe_gl3)
    if(NOT TARGET SDL::SDL)
        add_library(SDL::SDL INTERFACE IMPORTED)
        target_link_libraries(SDL::SDL INTERFACE SDL3::SDL3)
        target_compile_definitions(SDL::SDL INTERFACE RMLUI_SDL_VERSION_MAJOR=3)
    endif()
    if(NOT TARGET SDL_image::SDL_image)
        add_library(SDL_image::SDL_image INTERFACE IMPORTED)
        target_link_libraries(SDL_image::SDL_image INTERFACE SDL3_image::SDL3_image)
    endif()
    if(NOT TARGET rmlui_backend_common_headers)
        add_library(rmlui_backend_common_headers INTERFACE)
        target_include_directories(rmlui_backend_common_headers INTERFACE
            "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends"
        )
        target_sources(rmlui_backend_common_headers INTERFACE
            "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Backend.h"
        )
    endif()

    add_library(rmlui_backend_SDL_GL3_probe INTERFACE)
    target_sources(rmlui_backend_SDL_GL3_probe INTERFACE
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Platform_SDL.cpp"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Backend_SDL_GL3.cpp"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Platform_SDL.h"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.h"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Include_GL3.h"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends/RmlUi_Backend.h"
    )
    target_include_directories(rmlui_backend_SDL_GL3_probe INTERFACE
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends"
    )
    target_link_libraries(rmlui_backend_SDL_GL3_probe INTERFACE
        rmlui_backend_common_headers
        SDL::SDL
        SDL_image::SDL_image
    )
    if(UNIX)
        target_link_libraries(rmlui_backend_SDL_GL3_probe INTERFACE ${CMAKE_DL_LIBS})
    endif()
    if(EMSCRIPTEN)
        target_link_libraries(rmlui_backend_SDL_GL3_probe INTERFACE OpenGL::GL)
    endif()

    add_library(rmlui_shell_gl3 STATIC
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/shell/src/PlatformExtensions.cpp"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/shell/src/RendererExtensions.cpp"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/shell/src/Shell.cpp"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/shell/src/ShellFileInterface.cpp"
    )
    set_common_target_options(rmlui_shell_gl3)
    target_include_directories(rmlui_shell_gl3 PUBLIC
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Samples/shell/include"
        "${RMLUI_BGFX_RMLUI_SOURCE_DIR}/Backends"
    )
    target_compile_definitions(rmlui_shell_gl3 PRIVATE RMLUI_RENDERER_GL3)
    target_link_libraries(rmlui_shell_gl3
        PRIVATE rmlui_backend_SDL_GL3_probe
        PUBLIC rmlui_core rmlui_debugger
    )

    add_executable(rmlui_bgfx_sample_effects_probe_gl3 WIN32
        "${CMAKE_CURRENT_LIST_DIR}/effects_probe/src/main.cpp"
    )
    set_common_target_options(rmlui_bgfx_sample_effects_probe_gl3)
    target_compile_definitions(rmlui_bgfx_sample_effects_probe_gl3 PRIVATE
        RMLUI_BGFX_EFFECTS_PROBE_DATA_DIR="${CMAKE_CURRENT_LIST_DIR}/effects_probe/data"
    )
    target_link_libraries(rmlui_bgfx_sample_effects_probe_gl3 PRIVATE rmlui_shell_gl3)
endif()

if(BUILD_TESTING AND NOT TARGET rmlui_bgfx_preserve_backbuffer_readback)
    add_executable(rmlui_bgfx_preserve_backbuffer_readback
        "${CMAKE_CURRENT_LIST_DIR}/preserve_backbuffer_readback.cpp"
    )
    set_common_target_options(rmlui_bgfx_preserve_backbuffer_readback)
    target_compile_definitions(rmlui_bgfx_preserve_backbuffer_readback PRIVATE
        RMLUI_BGFX_SAMPLE_TEST_HOOKS=1
    )
    target_link_libraries(rmlui_bgfx_preserve_backbuffer_readback PRIVATE
        rmlui_backend_SDL_BGFX
        rmlui_core
    )
    add_dependencies(rmlui_bgfx_preserve_backbuffer_readback rmlui_bgfx_sample_shaders)

    foreach(_render_path IN ITEMS reference optimized)
        foreach(_preserve IN ITEMS 0 1)
            if(_preserve)
                set(_preserve_name enabled)
            else()
                set(_preserve_name disabled)
            endif()
            set(_test_name
                "rmlui_bgfx_preserve_backbuffer_${_render_path}_${_preserve_name}")
            add_test(NAME "${_test_name}"
                COMMAND rmlui_bgfx_preserve_backbuffer_readback
                    --render-path "${_render_path}"
                    --preserve "${_preserve}"
            )
            set_tests_properties("${_test_name}" PROPERTIES
                LABELS "gpu;readback;preserve-backbuffer"
                TIMEOUT 30
            )
        endforeach()
    endforeach()
endif()

if(BUILD_TESTING AND NOT TARGET rmlui_bgfx_frame_result_readback)
    add_executable(rmlui_bgfx_frame_result_readback
        "${CMAKE_CURRENT_LIST_DIR}/frame_result_readback.cpp")
    set_common_target_options(rmlui_bgfx_frame_result_readback)
    target_compile_definitions(rmlui_bgfx_frame_result_readback PRIVATE
        RMLUI_BGFX_SAMPLE_TEST_HOOKS=1)
    target_link_libraries(rmlui_bgfx_frame_result_readback PRIVATE
        rmlui_backend_SDL_BGFX rmlui_core)
    add_dependencies(rmlui_bgfx_frame_result_readback rmlui_bgfx_sample_shaders)
    foreach(_render_path IN ITEMS reference optimized)
        add_test(NAME "rmlui_bgfx_frame_result_${_render_path}"
            COMMAND rmlui_bgfx_frame_result_readback "${_render_path}")
        set_tests_properties("rmlui_bgfx_frame_result_${_render_path}" PROPERTIES
            LABELS "gpu;readback;frame-result" TIMEOUT 30 SKIP_RETURN_CODE 77)
    endforeach()
endif()

set(PROJECT_SOURCE_DIR "${_saved_project_source_dir}")

set(_rmlui_bgfx_sample_targets
    rmlui_bgfx_sample_animation
    rmlui_bgfx_sample_benchmark
    rmlui_bgfx_sample_bitmap_font
    rmlui_bgfx_sample_custom_log
    rmlui_bgfx_sample_data_binding
    rmlui_bgfx_sample_demo
    rmlui_bgfx_sample_drag
    rmlui_bgfx_sample_effects
    rmlui_bgfx_sample_effects_probe
    rmlui_bgfx_sample_effects_probe_gl3
    rmlui_bgfx_preserve_backbuffer_readback
    rmlui_bgfx_frame_result_readback
    rmlui_bgfx_sample_harfbuzz
    rmlui_bgfx_sample_invaders
    rmlui_bgfx_sample_load_document
    rmlui_bgfx_sample_lottie
    rmlui_bgfx_sample_lua_invaders
    rmlui_bgfx_sample_svg
    rmlui_bgfx_sample_transform
    rmlui_bgfx_sample_tree_view
    rmlui_bgfx_sample_variables
    rmlui_tutorial_drag
    rmlui_tutorial_template
)

add_custom_target(samples-all)
add_dependencies(samples-all rmlui_bgfx_sample_shaders)
foreach(_target IN LISTS _rmlui_bgfx_sample_targets)
    if(TARGET ${_target})
        add_dependencies(${_target} rmlui_bgfx_sample_shaders)
        add_dependencies(samples-all ${_target})
    endif()
endforeach()
