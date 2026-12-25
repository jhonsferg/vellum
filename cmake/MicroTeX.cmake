# SPDX-License-Identifier: MIT
# LaTeX formulas: hardened fork of MicroTeX (MIT), pinned to a commit.
include(FetchContent)

set(BUILD_STATIC ON CACHE BOOL "" FORCE)
set(HAVE_LOG OFF CACHE BOOL "" FORCE)

FetchContent_Declare(microtex
    GIT_REPOSITORY https://github.com/adayim/MicroTeX.git
    GIT_TAG da9a7f8fdd9622bb2bfab804e8e986bc149a41a0
    SOURCE_SUBDIR no-se-anade  # added below, without its install rules
)
FetchContent_MakeAvailable(microtex)

execute_process(
    COMMAND ${CMAKE_COMMAND} -DSOURCE=${microtex_SOURCE_DIR}
            -P ${CMAKE_SOURCE_DIR}/cmake/patches/microtex-casts.cmake
    RESULT_VARIABLE _vellum_patch)
if(NOT _vellum_patch EQUAL 0)
    message(FATAL_ERROR "No se pudo parchear MicroTeX")
endif()

add_subdirectory(${microtex_SOURCE_DIR} ${microtex_BINARY_DIR} EXCLUDE_FROM_ALL)
# One FreeType only. MicroTeX would link vcpkg's next to Skia's, the linker would
# keep the first for everybody, and that one cannot draw colour emoji (no PNG)
# nor matches the reference images. vcpkg's still provides the headers.
if(WIN32)
    foreach(_property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
        get_target_property(_libs microtex ${_property})
        if(_libs)
            list(FILTER _libs EXCLUDE REGEX "freetype")
            set_property(TARGET microtex PROPERTY ${_property} ${_libs})
        endif()
    endforeach()
    target_link_libraries(microtex PRIVATE skia::skia)
endif()

set(VELLUM_MICROTEX_INCLUDES ${microtex_SOURCE_DIR}/lib ${microtex_BINARY_DIR}/lib)
set(VELLUM_MATH_SOURCE_DIR ${microtex_SOURCE_DIR}/res)

install(FILES ${VELLUM_MATH_SOURCE_DIR}/lm-math/latinmodern-math.otf
              ${VELLUM_MATH_SOURCE_DIR}/lm-math/README
        DESTINATION ${VELLUM_DATA_DIR}/math/lm-math COMPONENT vellum)
install(DIRECTORY ${VELLUM_MATH_SOURCE_DIR}/tex DESTINATION ${VELLUM_DATA_DIR}/math COMPONENT vellum)
