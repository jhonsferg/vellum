# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.24)

include(cmake/Version.cmake)
project(vellum VERSION ${VELLUM_VERSION} LANGUAGES C CXX)
if(WIN32)
  enable_language(RC)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(VELLUM_BUILD_TESTS "Build tests" ON)
option(VELLUM_ENABLE_SANITIZERS "Enable ASan/UBSan" OFF)
option(VELLUM_ENABLE_SCRIPTING "Permite guiar la app con VELLUM_SCRIPT (pruebas y capturas)" OFF)
option(VELLUM_ENABLE_MATH "Fórmulas LaTeX (descarga MicroTeX; requiere FreeType)" ON)
set(VELLUM_GRAPHVIZ "bundled" CACHE STRING
    "Graphviz para los diagramas: bundled (descargado y parcheado), system u off")
set_property(CACHE VELLUM_GRAPHVIZ PROPERTY STRINGS bundled system off)
option(VELLUM_USE_TREE_SITTER
       "Habilita syntax highlighting basado en tree-sitter (experimental, requiere red)" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

include(cmake/CompilerWarnings.cmake)
include(cmake/Sanitizers.cmake)
include(cmake/StaticAnalysis.cmake)
# Where resources go on install: on Windows, next to the executable.
include(GNUInstallDirs)
if(WIN32)
  set(VELLUM_BIN_DIR .)
  set(VELLUM_DATA_DIR .)
  set(VELLUM_LICENSE_DIR licenses)
else()
  set(VELLUM_BIN_DIR ${CMAKE_INSTALL_BINDIR})
  set(VELLUM_DATA_DIR ${CMAKE_INSTALL_DATADIR}/vellum)
  set(VELLUM_LICENSE_DIR ${CMAKE_INSTALL_DATADIR}/licenses/vellum)
endif()

if(WIN32)
  # windows.h (pulled in by curl among others) would define min and max macros,
  # which break Skia's headers and std::min.
  add_compile_definitions(NOMINMAX)
  # Microsoft's headers call standard C functions (getenv, sscanf) deprecated.
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
  # 8 MiB of stack, as on Linux (Windows gives 1): deeply nested formulas and
  # diagrams recurse.
  add_link_options(/STACK:8388608)
endif()

include(cmake/Skia.cmake)
include(cmake/Hunspell.cmake)
if(VELLUM_GRAPHVIZ STREQUAL "bundled")
  include(cmake/Graphviz.cmake)
endif()
if(VELLUM_ENABLE_MATH)
  include(cmake/MicroTeX.cmake)
endif()

# Note: third_party/md4c is a git submodule; run
# 'git submodule update --init --recursive' if it is empty.
# Only the parser library (md4c) is needed: the HTML/CLI conversion targets of
# the repository are turned off. Static: as a shared library, the installed
# executable would depend on the system having its own md4c.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(MD4C_BUILD_HTML OFF CACHE BOOL "" FORCE)
set(MD4C_BUILD_MD2HTML_EXECUTABLE OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/md4c)
# md4c is compiled from a patched copy (see the script).
set(_md4c_fixed ${CMAKE_BINARY_DIR}/md4c-patched/md4c.c)
add_custom_command(
  OUTPUT ${_md4c_fixed}
  COMMAND ${CMAKE_COMMAND} -DINPUT=${CMAKE_SOURCE_DIR}/third_party/md4c/src/md4c.c
          -DOUTPUT=${_md4c_fixed} -P ${CMAKE_SOURCE_DIR}/cmake/patches/apply-md4c.cmake
  DEPENDS ${CMAKE_SOURCE_DIR}/third_party/md4c/src/md4c.c
          ${CMAKE_SOURCE_DIR}/cmake/patches/apply-md4c.cmake
  VERBATIM)
# The custom command must belong to the directory that declares the target.
add_custom_target(vellum_md4c_patch DEPENDS ${_md4c_fixed})
set_source_files_properties(${_md4c_fixed} TARGET_DIRECTORY md4c PROPERTIES GENERATED TRUE)
set_property(TARGET md4c PROPERTY SOURCES ${_md4c_fixed})
add_dependencies(md4c vellum_md4c_patch)

add_subdirectory(src/i18n)
add_subdirectory(src/mdcore)
add_subdirectory(src/platform)
add_subdirectory(src/render)
add_subdirectory(src/editor)
add_subdirectory(src/ui)
add_subdirectory(src/app)
include(cmake/Install.cmake)
if(WIN32)
  # ICU reads its data from this file, next to each executable.
  foreach(_dir src/app tests)
    file(COPY ${SKIA_SOURCE_DIR}/third_party/externals/icu/common/icudtl.dat
         DESTINATION ${CMAKE_BINARY_DIR}/${_dir})
  endforeach()
  include(packaging/windows/installer.cmake)
else()
  include(packaging/linux/packages.cmake)
endif()

if(VELLUM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
