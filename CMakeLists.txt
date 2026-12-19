cmake_minimum_required(VERSION 3.22)
project(ced VERSION 0.1.1 LANGUAGES C)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(FC_FETCH_DEPS "Download missing dependencies" ON)
option(FUI_BUILD_EDITOR "Build the sokol editor" ON)

add_library(ced_workspace STATIC src/workspace.c)
target_include_directories(ced_workspace PUBLIC include)
target_compile_features(ced_workspace PUBLIC c_std_11)
if(NOT MSVC)
  target_link_libraries(ced_workspace PUBLIC m)
endif()

if(FUI_BUILD_EDITOR)
  include(cmake/Dependencies.cmake)

  set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/shaders")
  set(shader_source "${CMAKE_CURRENT_SOURCE_DIR}/shaders/ui.glsl")
  set(shader_header "${shader_dir}/ui.glsl.h")
  add_custom_command(
    OUTPUT "${shader_header}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_dir}"
    COMMAND "${SOKOL_SHDC}" -i "${shader_source}" -o "${shader_header}" -l glsl410:hlsl5:metal_macos
    DEPENDS "${shader_source}"
    VERBATIM)

  add_library(ced_ui STATIC src/renderer.c src/sokol.c src/theme.c src/sysfont.c src/ui.c src/widgets.c src/app.c "${shader_header}")
  if(APPLE)
    set_source_files_properties(src/sokol.c PROPERTIES COMPILE_OPTIONS "-xobjective-c")
  endif()
  target_include_directories(ced_ui PUBLIC include PRIVATE "${shader_dir}")
  target_link_libraries(ced_ui PUBLIC ced_workspace sokol)
  add_executable(ced_editor src/demo.c)
  target_link_libraries(ced_editor PRIVATE ced_ui)
endif()
