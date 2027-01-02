cmake_minimum_required(VERSION 3.25)
project(NordCAM VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(NORDCAM_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
option(NORDCAM_GUI "Build the Qt application" ON)

# Settings shared by every target: strict warnings, hardened standard library,
# reproducible floating point (never -ffast-math; G-code must not vary).
add_library(nordcam_flags INTERFACE)
if(MSVC)
  target_compile_options(nordcam_flags INTERFACE /W4 /permissive- /utf-8 /fp:precise /sdl /guard:cf)
  target_compile_definitions(nordcam_flags INTERFACE _USE_MATH_DEFINES NOMINMAX _MSVC_STL_HARDENING=1)
else()
  target_compile_options(nordcam_flags INTERFACE -Wall -Wextra -Wshadow -Wnon-virtual-dtor
    -Wold-style-cast -Wconversion -Wno-sign-conversion -ffp-contract=off -fstack-protector-strong)
  target_compile_definitions(nordcam_flags INTERFACE _GLIBCXX_ASSERTIONS)
  if(NORDCAM_SANITIZE)
    target_compile_options(nordcam_flags INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(nordcam_flags INTERFACE -fsanitize=address,undefined)
  endif()
endif()

find_package(Clipper2 REQUIRED)
set(NORDCAM_CLIPPER Clipper2::Clipper2)
# Some distributions (CachyOS/Arch) ship a libClipper2.a stripped of its code.
# The same package exports all of Clipper2 from libmanifold, so fall back to that.
if(UNIX) # with MSVC the test program is a debug build, which does not fit the release library
  include(CheckCXXSourceCompiles)
  set(CMAKE_REQUIRED_LIBRARIES Clipper2::Clipper2)
  check_cxx_source_compiles("#include <clipper2/clipper.h>
  int main() { Clipper2Lib::Paths64 p; return int(Clipper2Lib::Union(p, Clipper2Lib::FillRule::NonZero).size()); }" NORDCAM_CLIPPER_LINKS)
  unset(CMAKE_REQUIRED_LIBRARIES)
  if(NOT NORDCAM_CLIPPER_LINKS)
    find_library(NORDCAM_MANIFOLD manifold REQUIRED)
    set(NORDCAM_CLIPPER ${NORDCAM_MANIFOLD})
  endif()
endif()
find_package(Lua REQUIRED)

add_library(nordcam_core STATIC
  src/core/geometry.cpp src/core/sketch.cpp src/core/expert.cpp src/core/region.cpp src/core/tool.cpp src/core/mill.cpp src/core/solid.cpp src/core/milling.cpp src/core/mill_contour.cpp src/core/mill_rough.cpp
  src/core/mill_thread.cpp src/core/mill_dynamic.cpp src/core/mill_model.cpp src/core/mill_surface.cpp src/core/finished.cpp src/core/stickout.cpp src/core/relief.cpp src/core/progress.cpp src/core/offset.cpp src/core/catalog.cpp src/core/turning.cpp src/core/route.cpp src/core/groove_dynamic.cpp src/core/simulate.cpp src/core/results_file.cpp src/core/post.cpp src/core/machine.cpp src/core/chuck.cpp)
target_include_directories(nordcam_core PUBLIC src PRIVATE SYSTEM ${LUA_INCLUDE_DIR})
target_link_libraries(nordcam_core PUBLIC nordcam_flags PRIVATE ${NORDCAM_CLIPPER} ${LUA_LIBRARIES})

find_package(OpenCASCADE REQUIRED)
add_library(nordcam_cad STATIC src/cad/shapes.cpp src/cad/solids.cpp src/cad/holes.cpp src/cad/pick.cpp src/cad/triangles.cpp)
target_include_directories(nordcam_cad SYSTEM PUBLIC ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(nordcam_cad PUBLIC nordcam_core TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKGeomAlgo
  TKTopAlgo TKPrim TKBO TKBool TKFillet TKOffset TKShHealing TKMesh TKDESTEP TKDESTL TKDEIGES TKXSBase)

enable_testing()
find_package(GTest REQUIRED)
include(GoogleTest)
add_executable(nordcam_tests tests/test_core.cpp tests/test_turning.cpp tests/test_cuts.cpp tests/test_rough.cpp tests/test_corners.cpp tests/test_groove.cpp tests/test_ways.cpp tests/test_chuck.cpp tests/test_mill.cpp tests/test_solid.cpp tests/test_milling.cpp tests/test_mill_contour.cpp tests/test_mill_rough.cpp tests/test_mill_thread.cpp tests/test_mill_dynamic.cpp tests/test_mill_tilted.cpp tests/test_mill_turning.cpp tests/test_mill_surface.cpp tests/test_mill_model.cpp tests/test_finished.cpp tests/test_stickout.cpp tests/test_relief.cpp tests/test_sketch.cpp tests/test_solids.cpp tests/test_progress.cpp tests/test_cad.cpp tests/test_pick.cpp tests/test_kept.cpp)
target_link_libraries(nordcam_tests PRIVATE nordcam_cad GTest::gtest_main)
target_compile_definitions(nordcam_tests PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}")
gtest_discover_tests(nordcam_tests DISCOVERY_TIMEOUT 60)

if(NORDCAM_GUI)
  add_subdirectory(src/app)
endif()
