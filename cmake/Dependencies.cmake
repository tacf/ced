# Prefer installed packages; otherwise build pinned upstream sources in-tree.
include(FetchContent)
set(FC_SDL_TAG "release-3.4.20" CACHE STRING "SDL source revision")
set(FC_TTF_TAG "release-3.2.2" CACHE STRING "SDL_ttf source revision")
set(FC_SHADERCROSS_TAG "1ca46e0ef7a9e50c706e7be6ef73ce467bac3b2e" CACHE STRING "SDL_shadercross source revision")

function(fc_require_fetch package)
  if(NOT FC_FETCH_DEPS)
    message(FATAL_ERROR "${package} not found. Install its development package, set CMAKE_PREFIX_PATH, or enable FC_FETCH_DEPS.")
  endif()
  message(STATUS "${package}: not found locally; fetching pinned source")
endfunction()

# FetchContent reuses its checkout in the build directory.
# Do not update pinned revisions on every edit/build.
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Skip dependency update checks")
# Older transitive CMake projects may require this compatibility floor on CMake 4.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.0 AND NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()
find_package(SDL3 3.2.6 QUIET CONFIG)
if(NOT TARGET SDL3::SDL3)
  fc_require_fetch(SDL3)
  set(SDL_SHARED ON CACHE BOOL "Build shared SDL" )
  set(SDL_STATIC ON CACHE BOOL "Build static SDL" )
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "SDL test library")
  set(SDL_TESTS OFF CACHE BOOL "SDL tests")
  set(SDL_EXAMPLES OFF CACHE BOOL "SDL examples")
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG ${FC_SDL_TAG}
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(SDL3)
  set(fc_sdl_fetched TRUE)
else()
  message(STATUS "SDL3: using installed package")
endif()

# Do not mix installed SDL satellite binaries with a separately fetched SDL.
# In that case build the satellites against the same SDL target instead.
if(NOT fc_sdl_fetched)
  find_package(SDL3_ttf 3.2 QUIET CONFIG)
endif()
if(NOT TARGET SDL3_ttf::SDL3_ttf)
  fc_require_fetch(SDL3_ttf)
  if(TARGET SDL3::SDL3-shared)
    set(BUILD_SHARED_LIBS ON)
  else()
    set(BUILD_SHARED_LIBS OFF)
  endif()
  set(SDLTTF_VENDORED ON CACHE BOOL "Use bundled FreeType and HarfBuzz")
  set(SDLTTF_HARFBUZZ ON CACHE BOOL "Enable text shaping")
  set(SDLTTF_PLUTOSVG OFF CACHE BOOL "Optional SVG emoji support")
  set(SDLTTF_SAMPLES OFF CACHE BOOL "SDL_ttf samples")
  set(SDLTTF_INSTALL OFF CACHE BOOL "Install SDL_ttf separately")
  FetchContent_Declare(SDL3_ttf
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
    GIT_TAG ${FC_TTF_TAG}
    GIT_SHALLOW TRUE
    GIT_SUBMODULES external/freetype external/harfbuzz external/plutosvg external/plutovg
    GIT_SUBMODULES_RECURSE TRUE)
  FetchContent_MakeAvailable(SDL3_ttf)
else()
  message(STATUS "SDL3_ttf: using installed package")
endif()

if(NOT fc_sdl_fetched)
  find_package(SDL3_shadercross 3.0 QUIET CONFIG)
endif()
if(NOT TARGET SDL3_shadercross::SDL3_shadercross)
  fc_require_fetch(SDL3_shadercross)
  # DXC and SPIRV-Cross are C++ dependencies.
  enable_language(CXX)
  set(SDLSHADERCROSS_VENDORED ON CACHE BOOL "Build bundled shader compilers")
  set(SDLSHADERCROSS_DXC ON CACHE BOOL "Required for runtime HLSL compilation")
  set(SDLSHADERCROSS_CLI OFF CACHE BOOL "Standalone shader compiler CLI")
  set(SDLSHADERCROSS_TESTS OFF CACHE BOOL "Shadercross tests")
  set(SDLSHADERCROSS_INSTALL OFF CACHE BOOL "Install shadercross separately")
  set(SDLSHADERCROSS_SPIRVCROSS_SHARED ON CACHE BOOL "Shared SPIRV-Cross")
  if(TARGET SDL3::SDL3-shared)
    set(SDLSHADERCROSS_SHARED ON CACHE BOOL "Shared shadercross")
    set(SDLSHADERCROSS_STATIC OFF CACHE BOOL "Static shadercross")
  else()
    set(SDLSHADERCROSS_SHARED OFF CACHE BOOL "Shared shadercross")
    set(SDLSHADERCROSS_STATIC ON CACHE BOOL "Static shadercross")
  endif()
  FetchContent_Declare(SDL3_shadercross
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_shadercross.git
    GIT_TAG ${FC_SHADERCROSS_TAG}
    GIT_SUBMODULES_RECURSE TRUE)
  FetchContent_MakeAvailable(SDL3_shadercross)
else()
  message(STATUS "SDL3_shadercross: using installed package")
endif()
