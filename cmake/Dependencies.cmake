# Sokol headers and the sokol-shdc shader compiler at pinned revisions.
include(FetchContent)
set(FC_SOKOL_TAG "93aa187b5d387cc24b7290b3ca3f13f61e139e7c" CACHE STRING "sokol source revision")
set(FC_SOKOL_SHDC_TAG "4f5b2796806875dcf0a5a5dfa9f9dab462726a5e" CACHE STRING "sokol-tools-bin revision")
set(FC_SOKOL_DIR "" CACHE PATH "Local sokol checkout (skips download)")

function(fc_require_fetch package)
  if(NOT FC_FETCH_DEPS)
    message(FATAL_ERROR "${package} not found. Provide it locally or enable FC_FETCH_DEPS.")
  endif()
  message(STATUS "${package}: not found locally, fetching pinned revision")
endfunction()

# Reuse the existing checkout instead of checking for updates on every build.
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Skip dependency update checks")

if(FC_SOKOL_DIR)
  set(fc_sokol_dir "${FC_SOKOL_DIR}")
  message(STATUS "sokol: using ${fc_sokol_dir}")
else()
  fc_require_fetch(sokol)
  FetchContent_Declare(sokol URL "https://github.com/floooh/sokol/archive/${FC_SOKOL_TAG}.tar.gz"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(sokol)
  set(fc_sokol_dir "${sokol_SOURCE_DIR}")
endif()

add_library(sokol INTERFACE)
target_include_directories(sokol SYSTEM INTERFACE "${fc_sokol_dir}" "${fc_sokol_dir}/util"
  "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
# The editor keeps its own main() and calls sapp_run().
target_compile_definitions(sokol INTERFACE SOKOL_NO_ENTRY)

if(APPLE)
  target_compile_definitions(sokol INTERFACE SOKOL_METAL)
  target_link_libraries(sokol INTERFACE "-framework Cocoa" "-framework QuartzCore" "-framework Metal"
    "-framework MetalKit")
elseif(WIN32)
  target_compile_definitions(sokol INTERFACE SOKOL_D3D11)
else()
  find_package(X11 REQUIRED)
  find_package(OpenGL REQUIRED)
  find_package(Threads REQUIRED)
  target_compile_definitions(sokol INTERFACE SOKOL_GLCORE)
  target_link_libraries(sokol INTERFACE X11::X11 X11::Xi X11::Xcursor OpenGL::GL Threads::Threads ${CMAKE_DL_LIBS})
endif()

find_program(SOKOL_SHDC sokol-shdc)
if(NOT SOKOL_SHDC)
  fc_require_fetch(sokol-shdc)
  if(WIN32)
    set(fc_shdc_path "win32/sokol-shdc.exe")
  elseif(APPLE)
    if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
      set(fc_shdc_path "osx_arm64/sokol-shdc")
    else()
      set(fc_shdc_path "osx/sokol-shdc")
    endif()
  elseif(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
    set(fc_shdc_path "linux_arm64/sokol-shdc")
  else()
    set(fc_shdc_path "linux/sokol-shdc")
  endif()
  get_filename_component(fc_shdc_name "${fc_shdc_path}" NAME)
  set(SOKOL_SHDC "${CMAKE_BINARY_DIR}/_deps/sokol-shdc/${FC_SOKOL_SHDC_TAG}/${fc_shdc_name}")
  if(NOT EXISTS "${SOKOL_SHDC}")
    file(DOWNLOAD
      "https://raw.githubusercontent.com/floooh/sokol-tools-bin/${FC_SOKOL_SHDC_TAG}/bin/${fc_shdc_path}"
      "${SOKOL_SHDC}" STATUS fc_shdc_status)
    list(GET fc_shdc_status 0 fc_shdc_code)
    if(NOT fc_shdc_code EQUAL 0)
      file(REMOVE "${SOKOL_SHDC}")
      message(FATAL_ERROR "sokol-shdc download failed: ${fc_shdc_status}")
    endif()
    file(CHMOD "${SOKOL_SHDC}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
      WORLD_READ WORLD_EXECUTE)
  endif()
endif()
