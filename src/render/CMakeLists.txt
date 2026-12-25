# SPDX-License-Identifier: MIT

add_library(vellum_render STATIC
  gpu_context.cpp
  paragraph_builder.cpp
  document_renderer.cpp
  syntax_highlighter.cpp
  markdown_highlighter.cpp
  live_preview.cpp
  tree_sitter_highlighter.cpp
  diagram/activity.cpp
  diagram/diagram.cpp
  emoji.cpp
  diagram/class_diagram.cpp
  diagram/flowchart.cpp
  diagram/er.cpp
  diagram/gantt.cpp
  diagram/graphviz.cpp
  diagram/dot.cpp
  diagram/mindmap.cpp
  diagram/layout.cpp
  diagram/pie.cpp
  diagram/sequence.cpp
  theme.cpp
  fonts.cpp
  bundled_fonts.cpp
  image_store.cpp
  html.cpp
  svg.cpp
  math/math.cpp
  export/pdf.cpp
  export/html.cpp
  ${CMAKE_SOURCE_DIR}/third_party/md4c/src/md4c-html.c
)
set_source_files_properties(${CMAKE_SOURCE_DIR}/third_party/md4c/src/md4c-html.c
  PROPERTIES COMPILE_OPTIONS -w)
target_include_directories(vellum_render PRIVATE ${CMAKE_SOURCE_DIR}/third_party/md4c/src)

if(VELLUM_GRAPHVIZ STREQUAL "bundled")
  target_link_libraries(vellum_render PRIVATE vellum_graphviz)
  target_compile_definitions(vellum_render PRIVATE VELLUM_ENABLE_GRAPHVIZ)
elseif(VELLUM_GRAPHVIZ STREQUAL "system")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GRAPHVIZ REQUIRED IMPORTED_TARGET libgvc libcgraph)
  target_link_libraries(vellum_render PRIVATE PkgConfig::GRAPHVIZ)
  target_compile_definitions(vellum_render PRIVATE VELLUM_ENABLE_GRAPHVIZ)
endif()

if(VELLUM_ENABLE_MATH)
  target_link_libraries(vellum_render PRIVATE microtex)
  target_include_directories(vellum_render SYSTEM PRIVATE ${VELLUM_MICROTEX_INCLUDES})
  target_compile_definitions(vellum_render PRIVATE
    VELLUM_ENABLE_MATH VELLUM_MATH_SOURCE_DIR="${VELLUM_MATH_SOURCE_DIR}")
endif()

# See svg.cpp: the Skia SVG classes change size when compiled with ASan.
if(VELLUM_ENABLE_SANITIZERS)
  set_source_files_properties(svg.cpp PROPERTIES COMPILE_OPTIONS "-fno-sanitize=address")
endif()

find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

target_include_directories(vellum_render PUBLIC
  ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(vellum_render
  PUBLIC
    skia::skia
    vellum_mdcore
    vellum_platform
  PRIVATE
    vellum_editor  # preprocess(), for the blocks of the live view
    vellum_i18n
    CURL::libcurl
    Threads::Threads
    vellum_compiler_warnings
    vellum_sanitizers
)

# On Linux Skia uses the system libjpeg and libwebp; on Windows it builds its own.
if(NOT WIN32)
  target_link_libraries(vellum_render PRIVATE jpeg webp webpdemux)
endif()

# Last resort to find the bundled fonts (tests and source tree); the executable
# first looks next to itself or where it is installed.
target_compile_definitions(vellum_render PRIVATE
  VELLUM_BUNDLED_FONTS_DIR="${CMAKE_SOURCE_DIR}/assets/fonts"
)

# ─── tree-sitter (optional) ─────────────────────────────────────────
#
# VELLUM_USE_TREE_SITTER is OFF by default: TreeSitterHighlighter (see
# tree_sitter_highlighter.cpp) delegates to the manual scanning of
# SyntaxHighlighter when the macro is not defined, so the default build does not
# change at all.
#
# When enabled, tree-sitter and the C/C++ grammars are downloaded through
# FetchContent. Because FetchContent aborts configuration with FATAL_ERROR if
# the clone fails, the repository is first checked for reachability: without
# network we warn and build without the feature instead of breaking the build.
if(VELLUM_USE_TREE_SITTER)
    include(FetchContent)

    execute_process(
        COMMAND git ls-remote --exit-code https://github.com/tree-sitter/tree-sitter.git HEAD
        RESULT_VARIABLE _vellum_ts_probe
        OUTPUT_QUIET
        ERROR_QUIET
        TIMEOUT 10
    )
    if(NOT _vellum_ts_probe EQUAL 0)
        message(WARNING
            "vellum: tree-sitter no es alcanzable (¿sin red?) — "
            "se compila SIN soporte de tree-sitter (VELLUM_USE_TREE_SITTER desactivado)")
        set(VELLUM_USE_TREE_SITTER OFF)
    endif()
endif()

if(VELLUM_USE_TREE_SITTER)
    FetchContent_Declare(tree_sitter
        GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter.git
        GIT_TAG fc8c1863e2e5724a0c40bb6e6cfc8631bfe5908b) # v0.24.4
    FetchContent_Declare(tree_sitter_c
        GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter-c.git
        GIT_TAG 3efee11f784605d44623d7dadd6cd12a0f73ea92) # v0.23.4
    FetchContent_Declare(tree_sitter_cpp
        GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter-cpp.git
        GIT_TAG f41e1a044c8a84ea9fa8577fdd2eab92ec96de02) # v0.23.4

    FetchContent_MakeAvailable(tree_sitter)

    if(NOT TARGET tree-sitter)
        message(WARNING
            "vellum: FetchContent no expuso el target 'tree-sitter' — "
            "se compila SIN soporte de tree-sitter (VELLUM_USE_TREE_SITTER desactivado)")
        set(VELLUM_USE_TREE_SITTER OFF)
    endif()
endif()

if(VELLUM_USE_TREE_SITTER)
    FetchContent_GetProperties(tree_sitter_c)
    if(NOT tree_sitter_c_POPULATED)
        FetchContent_Populate(tree_sitter_c)
    endif()
    FetchContent_GetProperties(tree_sitter_cpp)
    if(NOT tree_sitter_cpp_POPULATED)
        FetchContent_Populate(tree_sitter_cpp)
    endif()

    # tree-sitter-c and tree-sitter-cpp ship no build system for their C runtime
    # (Node/Rust bindings only): their src/parser.c (plus external scanner, if the
    # grammar has one) is compiled directly as a static library.
    add_library(vellum_ts_grammar_c STATIC ${tree_sitter_c_SOURCE_DIR}/src/parser.c)
    target_include_directories(vellum_ts_grammar_c PRIVATE ${tree_sitter_c_SOURCE_DIR}/src)
    foreach(_ext c cc)
        if(EXISTS ${tree_sitter_c_SOURCE_DIR}/src/scanner.${_ext})
            target_sources(vellum_ts_grammar_c PRIVATE ${tree_sitter_c_SOURCE_DIR}/src/scanner.${_ext})
        endif()
    endforeach()

    add_library(vellum_ts_grammar_cpp STATIC ${tree_sitter_cpp_SOURCE_DIR}/src/parser.c)
    target_include_directories(vellum_ts_grammar_cpp PRIVATE ${tree_sitter_cpp_SOURCE_DIR}/src)
    foreach(_ext c cc)
        if(EXISTS ${tree_sitter_cpp_SOURCE_DIR}/src/scanner.${_ext})
            target_sources(vellum_ts_grammar_cpp PRIVATE ${tree_sitter_cpp_SOURCE_DIR}/src/scanner.${_ext})
        endif()
    endforeach()

    target_compile_definitions(vellum_render PUBLIC VELLUM_USE_TREE_SITTER=1)
    target_link_libraries(vellum_render PRIVATE
        tree-sitter
        vellum_ts_grammar_c
        vellum_ts_grammar_cpp
    )
endif()
