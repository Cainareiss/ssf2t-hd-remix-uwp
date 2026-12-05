cmake_minimum_required(VERSION 3.25)
project(ssf2t_uwp_game LANGUAGES C CXX)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    message(FATAL_ERROR "The native game target requires the WindowsStore UWP toolchain")
endif()
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(SSF2T_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(SSF2T_RUNTIME_SOURCE "${SSF2T_ROOT}/out/rexglue-uwp" CACHE PATH "Prepared UWP ReXGlue source")
if(NOT EXISTS "${SSF2T_RUNTIME_SOURCE}/ssf2t-uwp-source.txt")
    message(FATAL_ERROR "Prepare the pinned runtime with uwp/prepare-runtime.py --with-dependencies")
endif()
find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${SSF2T_ROOT}/tools/codegen-linux.py" --check
    RESULT_VARIABLE _guest_status)
if(NOT _guest_status EQUAL 0)
    message(FATAL_ERROR "The real generated/base image is missing or stale; no placeholder is used")
endif()
set(REXGLUE_USE_D3D12 ON CACHE BOOL "" FORCE)
set(REXGLUE_USE_VULKAN OFF CACHE BOOL "" FORCE)
set(REXGLUE_ENABLE_TRACY OFF CACHE BOOL "" FORCE)
set(REXGLUE_ENABLE_PERF_COUNTERS OFF CACHE BOOL "" FORCE)
set(REXGLUE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${SSF2T_RUNTIME_SOURCE}" runtime)
include("${SSF2T_RUNTIME_SOURCE}/cmake/rexglue_helpers.cmake")
set(_guest_dir "${SSF2T_ROOT}/generated/base")
include("${_guest_dir}/sources.cmake")
add_library(ssf2t_guest_base013 OBJECT ${GENERATED_SOURCES})
target_include_directories(ssf2t_guest_base013 PRIVATE "${_guest_dir}")
target_link_libraries(ssf2t_guest_base013 PRIVATE rex::runtime)
target_precompile_headers(ssf2t_guest_base013 PRIVATE "${_guest_dir}/ssf2t_hd_remix_pch.h")
target_compile_options(ssf2t_guest_base013 PRIVATE -fasync-exceptions -g0)
rexglue_apply_target_settings(ssf2t_guest_base013)
add_custom_target(check_guest_image
    COMMAND "${Python3_EXECUTABLE}" "${SSF2T_ROOT}/tools/codegen-linux.py" --check VERBATIM)
add_dependencies(ssf2t_guest_base013 check_guest_image)
add_executable(ssf2t_uwp WIN32 main.cpp
    "${SSF2T_ROOT}/src/gpu_fence_wait.cpp"
    "${SSF2T_ROOT}/src/game_files.cpp" "${SSF2T_ROOT}/src/stfs.cpp"
    "${SSF2T_ROOT}/src/localization/ui_text.cpp" "${SSF2T_ROOT}/src/localization/pt_br_ui_text.cpp"
    "${SSF2T_ROOT}/src/localization/game_text.cpp" "${SSF2T_ROOT}/src/localization/pt_br_game_text.cpp")
target_compile_definitions(ssf2t_uwp PRIVATE SSF2T_TITLE_UPDATE_IMAGE=0)
target_include_directories(ssf2t_uwp PRIVATE "${SSF2T_ROOT}/src")
# ImGui's implementation already lives in rexruntime. Import only its public
# headers here: linking the OBJECT library again would duplicate global state.
target_include_directories(ssf2t_uwp PRIVATE
    $<TARGET_PROPERTY:imgui::imgui,INTERFACE_INCLUDE_DIRECTORIES>)
target_link_libraries(ssf2t_uwp PRIVATE rex::runtime ssf2t_guest_base013 windowsapp xinputuap)
rexglue_configure_target(ssf2t_uwp GPU_PLUGINS xenos)

set_target_properties(ssf2t_uwp PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
