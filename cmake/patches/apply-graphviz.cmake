# SPDX-License-Identifier: MIT
# Applies graphviz-leaks.patch to a Graphviz source tree. Repeating it does
# nothing. By hand:  cmake -DSOURCE=<folder> -P cmake/patches/apply-graphviz.cmake
if(NOT SOURCE)
    message(FATAL_ERROR "Falta -DSOURCE=<carpeta de Graphviz>")
endif()
find_program(PATCH_PROGRAM patch REQUIRED)
set(_patch "${CMAKE_CURRENT_LIST_DIR}/graphviz-leaks.patch")

# If it can be reverted, it was already applied.
execute_process(COMMAND ${PATCH_PROGRAM} -p1 --reverse --dry-run --force -i ${_patch}
    WORKING_DIRECTORY ${SOURCE} RESULT_VARIABLE _applied OUTPUT_QUIET ERROR_QUIET)
if(_applied EQUAL 0)
    message(STATUS "vellum: Graphviz ya estaba parcheado")
    return()
endif()
execute_process(COMMAND ${PATCH_PROGRAM} -p1 --forward --force -i ${_patch}
    WORKING_DIRECTORY ${SOURCE} RESULT_VARIABLE _result OUTPUT_VARIABLE _output)
if(NOT _result EQUAL 0)
    message(FATAL_ERROR "El parche de Graphviz ya no encaja:\n${_output}")
endif()
message(STATUS "vellum: Graphviz parcheado")
