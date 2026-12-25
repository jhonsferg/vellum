# SPDX-License-Identifier: MIT
#
# Skia integration: it is not versioned (see .gitignore); it is pinned by commit
# in third_party/skia.version and downloaded and built by Python scripts
# orchestrated from here, instead of ExternalProject_Add, so that the internal
# Skia build (GN + Ninja) can be debugged directly (scripts/skia/build_skia.py
# can be run by hand without CMake).
#
# IMPORTANT: the first real Skia build is long (possibly 20-60+ minutes and
# several GB of download and compilation). This file only defines how that
# process is triggered: it does not run during configuration, only when
# something depends on skia::skia and `cmake --build` is run.

set(SKIA_CONFIG "dev" CACHE STRING "Config de build de Skia (dev/release)")
set(SKIA_SOURCE_DIR "${CMAKE_SOURCE_DIR}/third_party/skia")
set(SKIA_OUT_DIR "${SKIA_SOURCE_DIR}/out/${SKIA_CONFIG}")
set(SKIA_LIB "${SKIA_OUT_DIR}/libskia.a")
set(SKIA_SVG_LIB "${SKIA_OUT_DIR}/libsvg.a")

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Outside Windows, the libraries vellum links, all produced by the Skia build. Ninja
# must know that: in a fresh clone none of them exists yet.
set(_skia_linux_libs
    "${SKIA_LIB}"
    "${SKIA_SVG_LIB}"
    "${SKIA_OUT_DIR}/libskresources.a"
    "${SKIA_OUT_DIR}/libskparagraph.a"
    "${SKIA_OUT_DIR}/libskshaper.a"
    "${SKIA_OUT_DIR}/libskunicode_core.a"
    "${SKIA_OUT_DIR}/libskunicode_icu.a"
    "${SKIA_OUT_DIR}/libharfbuzz.a"
    "${SKIA_OUT_DIR}/libfreetype2.a"
    "${SKIA_OUT_DIR}/libicu.a"
    "${SKIA_OUT_DIR}/libpng.a"
    "${SKIA_OUT_DIR}/libskcms.a"
    "${SKIA_OUT_DIR}/libwuffs.a"
    "${SKIA_OUT_DIR}/libpiex.a"
    "${SKIA_OUT_DIR}/libdng_sdk.a"
    "${SKIA_OUT_DIR}/libzlib.a"
    "${SKIA_OUT_DIR}/libexpat.a"
)

# With Skia already built (continuous integration keeps it cached) it is not
# downloaded or built again.
option(VELLUM_SKIA_PREBUILT "Usar las bibliotecas de Skia ya compiladas" OFF)
if(VELLUM_SKIA_PREBUILT)
    add_custom_target(skia_build)
else()
    add_custom_command(
        OUTPUT ${_skia_linux_libs}
        COMMAND ${Python3_EXECUTABLE}
                "${CMAKE_SOURCE_DIR}/scripts/skia/fetch_skia.py"
        COMMAND ${Python3_EXECUTABLE}
                "${CMAKE_SOURCE_DIR}/scripts/skia/build_skia.py"
                --config "${SKIA_CONFIG}"
        DEPENDS "${CMAKE_SOURCE_DIR}/cmake/skia/args.gn.in"
                "${CMAKE_SOURCE_DIR}/scripts/skia/build_skia.py"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Descargando y compilando Skia (config=${SKIA_CONFIG}) — puede tardar bastante la primera vez"
        VERBATIM
    )

    add_custom_target(skia_build DEPENDS "${SKIA_LIB}")
endif()

# CMake checks at "generate" time that the INTERFACE_INCLUDE_DIRECTORIES of an
# IMPORTED target exist, even if nothing uses them yet, so they are created empty
# in advance. fetch_skia.py fills them the first time something really depends on
# skia::skia; this only keeps `cmake --preset ...` from failing where Skia has
# not been downloaded or built.
set(SKIA_INCLUDE_DIRS
    "${SKIA_SOURCE_DIR}"
    "${SKIA_SOURCE_DIR}/modules/skparagraph/include"
    "${SKIA_SOURCE_DIR}/modules/skshaper/include"
    "${SKIA_SOURCE_DIR}/modules/skunicode/include"
)
foreach(_skia_include_dir IN LISTS SKIA_INCLUDE_DIRS)
    file(MAKE_DIRECTORY "${_skia_include_dir}")
endforeach()

# Skia produces several static libraries besides libskia.a: the text layout
# modules (skparagraph/skshaper/skunicode) and all their vendored dependencies
# (see skia_use_system_*=false in args.gn.in). Any consumer of skia::skia needs
# the whole set. Their order is not always a clean DAG (e.g. skunicode_icu <->
# icu), so they are linked inside a LINK_GROUP with RESCAN (like GNU ld
# --start-group/--end-group) instead of guessing a topological order.
if(WIN32)
    # Names differ from Linux and the list depends on args.gn: take them all.
    # Requires Skia to be built before configuring.
    file(GLOB SKIA_EXTRA_STATIC_LIBS "${SKIA_OUT_DIR}/*.lib")
    if(NOT SKIA_EXTRA_STATIC_LIBS)
        message(FATAL_ERROR "Compila Skia antes: python scripts/skia/fetch_skia.py y "
                            "python scripts/skia/build_skia.py --config ${SKIA_CONFIG}")
    endif()
else()
    set(SKIA_EXTRA_STATIC_LIBS ${_skia_linux_libs})
endif()

find_package(Vulkan REQUIRED)
find_package(Threads REQUIRED)

# Fontconfig exists only on Linux, where SkFontMgr_New_FontConfig uses it (see
# paragraph_builder.cpp). On Windows the font manager is
# SkFontMgr_New_Custom_Directory (see cmake/Fonts.cmake), which needs no extra
# system library.
set(_vellum_skia_font_libs "")
if(NOT WIN32)
    find_package(Fontconfig REQUIRED)
    set(_vellum_skia_font_libs "Fontconfig::Fontconfig")
endif()

add_library(skia::skia STATIC IMPORTED GLOBAL)
if(WIN32)
    set(SKIA_LIB "${SKIA_OUT_DIR}/skia.lib")
    set(_vellum_skia_libs "${SKIA_EXTRA_STATIC_LIBS}")  # link.exe los relee solo
else()
    set(_vellum_skia_libs "$<LINK_GROUP:RESCAN,${SKIA_EXTRA_STATIC_LIBS}>")
endif()
set_target_properties(skia::skia PROPERTIES
    IMPORTED_LOCATION "${SKIA_LIB}"
    INTERFACE_INCLUDE_DIRECTORIES "${SKIA_INCLUDE_DIRS}"
    # These must match how the library was built (NDEBUG + Ganesh + Vulkan):
    # otherwise the headers declare classes of a different size than those of
    # libskia.a (memory corruption in Debug builds).
    INTERFACE_COMPILE_DEFINITIONS "SK_RELEASE;SK_GANESH;SK_VULKAN;SK_ENABLE_SVG"
    INTERFACE_LINK_LIBRARIES
        "${_vellum_skia_libs};Vulkan::Vulkan;${_vellum_skia_font_libs};Threads::Threads"
)
add_dependencies(skia::skia skia_build)
