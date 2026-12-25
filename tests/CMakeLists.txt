# SPDX-License-Identifier: MIT
#
# vellum test suite, on Catch2 v3. One executable per module so that CTest can
# isolate failures by area instead of a single monolithic binary.

include(FetchContent)

FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG fa43b77429ba76c462b1898d6cd2f2d7a9416b14 # v3.7.1
)
FetchContent_MakeAvailable(Catch2)

list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)

# With sanitizers, LeakSanitizer ignores what fontconfig retains.
set(VELLUM_TEST_ENV "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/lsan.supp")

# Allocation failures in the C parser. Needs the GNU/LLD --wrap option.
if(NOT MSVC AND NOT APPLE)
    add_executable(vellum_test_oom mdcore/test_oom.cpp)
    target_link_libraries(vellum_test_oom PRIVATE
        vellum_mdcore Catch2::Catch2WithMain vellum_sanitizers)
    target_link_options(vellum_test_oom PRIVATE
        "LINKER:--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free")
    catch_discover_tests(vellum_test_oom PROPERTIES ENVIRONMENT "${VELLUM_TEST_ENV}")
endif()

# vellum_test_mdcore -- smoke test of the C/C++ boundary (mdcore.hpp).
add_executable(vellum_test_mdcore mdcore/test_parser.cpp)
target_link_libraries(vellum_test_mdcore PRIVATE
    vellum_mdcore
    vellum_sanitizers
    Catch2::Catch2WithMain
)
catch_discover_tests(vellum_test_mdcore)

# vellum_test_render -- tests of ParagraphBuilder and DocumentRenderer.
add_executable(vellum_test_render render/test_paragraph_builder.cpp render/test_gpu_choice.cpp)
target_include_directories(vellum_test_render PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(vellum_test_render PRIVATE
    vellum_render
    vellum_ui
    vellum_app_utils
    vellum_sanitizers
    Catch2::Catch2WithMain
)
catch_discover_tests(vellum_test_render PROPERTIES ENVIRONMENT "${VELLUM_TEST_ENV}")

# vellum_test_images -- images, HTML, links and editor (no GPU).
add_executable(vellum_test_images render/test_images_links.cpp render/test_diagrams.cpp render/test_editor_style.cpp render/test_fonts.cpp render/test_golden.cpp)
target_include_directories(vellum_test_images PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_definitions(vellum_test_images PRIVATE
    VELLUM_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    VELLUM_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    VELLUM_DICTIONARIES_DIR="${CMAKE_SOURCE_DIR}/assets/dictionaries")
target_link_libraries(vellum_test_images PRIVATE
    vellum_render
    vellum_editor
    vellum_app_utils
    vellum_sanitizers
    Catch2::Catch2WithMain
)
catch_discover_tests(vellum_test_images PROPERTIES ENVIRONMENT "${VELLUM_TEST_ENV}")
if(WIN32)
  target_link_libraries(vellum_test_images PRIVATE ws2_32)  # its local HTTP server
endif()

# vellum_test_editor -- TextBuffer and the rest of the editor. text_buffer.h
# lives in src/editor/ (internal, not in the public include/), so that folder is
# added to the include path of this test target only.
add_executable(vellum_test_editor editor/test_text_buffer.cpp editor/test_search.cpp editor/test_outline.cpp editor/test_text_ops.cpp editor/test_preprocess.cpp)
target_include_directories(vellum_test_editor PRIVATE "${CMAKE_SOURCE_DIR}/src/editor")
target_link_libraries(vellum_test_editor PRIVATE
    vellum_editor
    vellum_sanitizers
    Catch2::Catch2WithMain
)
catch_discover_tests(vellum_test_editor)

# vellum_test_app -- tests of the application utilities (recent files,
# document_tab, etc.) that need no GPU or window.
add_executable(vellum_test_app app/test_recent_files.cpp app/test_tab_layout.cpp app/test_files.cpp app/test_export.cpp app/test_ui.cpp app/test_file_tree.cpp app/test_config.cpp)
target_include_directories(vellum_test_app PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(vellum_test_app PRIVATE
  PRIVATE vellum_ui
    vellum_app_utils
    vellum_sanitizers
    Catch2::Catch2WithMain
)
catch_discover_tests(vellum_test_app PROPERTIES ENVIRONMENT "${VELLUM_TEST_ENV}")

# Manual benchmark (not a test): ./build/release/tests/vellum_bench
add_executable(vellum_bench bench/bench_document.cpp)
target_include_directories(vellum_bench PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(vellum_bench PRIVATE vellum_app_utils vellum_render vellum_sanitizers)

# The application's manifest makes the code page UTF-8. Without it the test names
# and paths with accents reach the programs garbled.
if(WIN32)
  get_directory_property(_tests BUILDSYSTEM_TARGETS)
  foreach(_test IN LISTS _tests)
    get_target_property(_type ${_test} TYPE)
    if(_type STREQUAL "EXECUTABLE")
      target_sources(${_test} PRIVATE "${CMAKE_SOURCE_DIR}/packaging/windows/vellum.manifest")
    endif()
  endforeach()
endif()
