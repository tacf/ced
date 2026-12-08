cmake_minimum_required(VERSION 3.22)
project(ced VERSION 0.1.1 LANGUAGES C)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(FC_FETCH_DEPS "Download missing SDL dependencies" ON)
option(CED_BUILD_EDITOR "Build the SDL GPU editor" ON)

add_library(ced_workspace STATIC src/workspace.c)
target_include_directories(ced_workspace PUBLIC include)
target_compile_features(ced_workspace PUBLIC c_std_11)
if(NOT MSVC)
  target_link_libraries(ced_workspace PUBLIC m)
endif()

if(CED_BUILD_EDITOR)
  include(cmake/Dependencies.cmake)
  add_library(ced_renderer STATIC src/renderer.c)

  set(shader_header_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/shaders")
  set(shader_embed_script "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedShader.cmake")
  foreach(shader IN ITEMS vertex shape text)
    set(shader_source "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}.hlsl")
    set(shader_header "${shader_header_dir}/${shader}_hlsl.h")
    add_custom_command(
      OUTPUT "${shader_header}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_header_dir}"
      COMMAND "${CMAKE_COMMAND}"
        "-DINPUT=${shader_source}" "-DOUTPUT=${shader_header}"
        "-DSYMBOL=${shader}_hlsl" -P "${shader_embed_script}"
      DEPENDS "${shader_source}" "${shader_embed_script}"
      VERBATIM)
    target_sources(ced_renderer PRIVATE "${shader_header}")
  endforeach()

  target_include_directories(ced_renderer PRIVATE "${shader_header_dir}")
  target_link_libraries(ced_renderer PUBLIC ced_workspace SDL3::SDL3 SDL3_ttf::SDL3_ttf SDL3_shadercross::SDL3_shadercross)
  add_executable(ced_editor src/editor.c src/colors.c)
  target_link_libraries(ced_editor PRIVATE ced_renderer)
endif()
