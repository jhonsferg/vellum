# SPDX-License-Identifier: MIT

# TODO(vellum): decide whether SDL3 is vendored through FetchContent or
# required from the system (packaged by the user or CI). For now an installed
# SDL3 package exporting the CONFIG target SDL3::SDL3 is assumed (from the
# system package manager or vcpkg).
find_package(SDL3 REQUIRED CONFIG)

add_library(vellum_platform STATIC
  window.cpp
  input.cpp
  clipboard.cpp
  paths.cpp
)

target_include_directories(vellum_platform PUBLIC
  ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(vellum_platform
  PUBLIC
    SDL3::SDL3
  PRIVATE
    vellum_compiler_warnings
    vellum_sanitizers
)
