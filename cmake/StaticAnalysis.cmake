# SPDX-License-Identifier: MIT
#
# Defines the `tidy` target, which runs clang-tidy over src/ and include/ using
# compile_commands.json (needs CMAKE_EXPORT_COMPILE_COMMANDS=ON, already set in
# the root CMakeLists). Without clang-tidy, configuration does not fail; it only
# says so.

find_program(VELLUM_CLANG_TIDY_EXE NAMES clang-tidy)

if(VELLUM_CLANG_TIDY_EXE)
    file(GLOB_RECURSE VELLUM_TIDY_SOURCES
        CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/*.c"
        "${CMAKE_SOURCE_DIR}/src/*.cpp"
        "${CMAKE_SOURCE_DIR}/include/*.h"
        "${CMAKE_SOURCE_DIR}/include/*.hpp"
    )

    add_custom_target(tidy
        COMMAND ${VELLUM_CLANG_TIDY_EXE}
                -p "${CMAKE_BINARY_DIR}"
                ${VELLUM_TIDY_SOURCES}
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        COMMENT "Ejecutando clang-tidy sobre src/ e include/"
        VERBATIM
    )
else()
    message(STATUS "clang-tidy no encontrado — el target 'tidy' no estará disponible")
endif()
