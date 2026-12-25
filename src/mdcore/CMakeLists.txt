# SPDX-License-Identifier: MIT

add_library(vellum_mdcore STATIC
    parser.c
    ast.c
    ast_arena.c
    document.c
    # HTML entity table of md4c (its main target does not include it).
    ${CMAKE_SOURCE_DIR}/third_party/md4c/src/entity.c
)

target_include_directories(vellum_mdcore
    PUBLIC
        ${CMAKE_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/third_party/md4c/src
)

target_link_libraries(vellum_mdcore
    PRIVATE
        md4c
        vellum_compiler_warnings
        vellum_sanitizers
)

set_target_properties(vellum_mdcore PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
