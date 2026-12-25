# SPDX-License-Identifier: MIT
# Graphviz (EPL), downloaded, patched against its leaks and linked statically.
# Defines the vellum_graphviz target.
include(FetchContent)
include(ExternalProject)
if(POLICY CMP0225)
  cmake_policy(SET CMP0225 NEW)
endif()

find_package(BISON 3.0 REQUIRED)
find_package(FLEX REQUIRED)
find_package(EXPAT REQUIRED)  # HTML labels of Graphviz
find_package(Python3 REQUIRED COMPONENTS Interpreter)

FetchContent_Declare(graphviz_source
    URL https://gitlab.com/graphviz/graphviz/-/archive/16.1.3/graphviz-16.1.3.tar.gz
    URL_HASH SHA256=4e80e21cd5e7a5169b83bfcd27fe1ee6c3967e13faa24735ccbf8131bdd4a07b
    SOURCE_SUBDIR no-se-anade  # built separately, below
)
FetchContent_MakeAvailable(graphviz_source)

# Looked up here so that -DPATCH_PROGRAM reaches the script (Windows has no
# patch on PATH).
find_program(PATCH_PROGRAM patch REQUIRED)
execute_process(
    COMMAND ${CMAKE_COMMAND} -DSOURCE=${graphviz_source_SOURCE_DIR}
            -DPATCH_PROGRAM=${PATCH_PROGRAM}
            -P ${CMAKE_SOURCE_DIR}/cmake/patches/apply-graphviz.cmake
    RESULT_VARIABLE _vellum_patch)
if(NOT _vellum_patch EQUAL 0)
    message(FATAL_ERROR "No se pudo parchear Graphviz")
endif()

# Graphviz turns LTO on by itself. With clang that leaves bitcode the system
# linker cannot read.
if(NOT CMAKE_C_COMPILER_ID STREQUAL "GNU")
    set(_lists ${graphviz_source_SOURCE_DIR}/CMakeLists.txt)
    file(READ ${_lists} _text)
    string(REPLACE "set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)"
                   "set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)" _text "${_text}")
    file(WRITE ${_lists} "${_text}")
endif()

set(_build ${CMAKE_BINARY_DIR}/graphviz-build)
set(_flags "-w")  # sus avisos no son nuestros
# Keep paths of the build machine out of __FILE__.
if(NOT MSVC)
    string(APPEND _flags " -ffile-prefix-map=${CMAKE_BINARY_DIR}=.")
endif()
if(VELLUM_ENABLE_SANITIZERS)
    string(APPEND _flags " -g -fsanitize=address -fno-omit-frame-pointer")
endif()

# In link order.
set(_libraries
    plugin/dot_layout/libgvplugin_dot_layout.a
    lib/dotgen/libdotgen.a
    lib/ortho/libortho.a
    lib/gvc/libgvc.a
    lib/common/libcommon.a
    lib/pack/libpack.a
    lib/label/liblabel.a
    lib/pathplan/libpathplan.a
    lib/xdot/libxdot.a
    lib/cgraph/libcgraph.a
    lib/cdt/libcdt.a
    lib/util/libutil.a)
if(MSVC)
    list(TRANSFORM _libraries REPLACE "/lib([a-z_]+)\\.a$" "/\\1.lib")
endif()
list(TRANSFORM _libraries PREPEND ${_build}/)

# The separately built Graphviz needs the same dependencies as vellum.
set(_toolchain)
foreach(_var CMAKE_TOOLCHAIN_FILE VCPKG_TARGET_TRIPLET VCPKG_INSTALLED_DIR
        CMAKE_MSVC_RUNTIME_LIBRARY BISON_EXECUTABLE FLEX_EXECUTABLE)
    if(DEFINED ${_var})
        list(APPEND _toolchain "-D${_var}=${${_var}}")
    endif()
endforeach()

# Its configuration demands getopt even without the command line tools. Only
# gvpr uses it, which is not built.
set(_platform_args)
if(WIN32)
    list(APPEND _platform_args -DHAVE_GETOPT_H=1)
endif()

ExternalProject_Add(vellum_graphviz_build
    SOURCE_DIR ${graphviz_source_SOURCE_DIR}
    BINARY_DIR ${_build}
    CMAKE_ARGS
        -DCMAKE_BUILD_TYPE=Release
        ${_toolchain}
        ${_platform_args}
        -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
        -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
        -DCMAKE_C_FLAGS=${_flags}
        -DCMAKE_CXX_FLAGS=${_flags}
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON
        -DBUILD_SHARED_LIBS=OFF
        -DGRAPHVIZ_CLI=OFF
        -Dwith_sfdp=OFF
        -Dwith_digcola=OFF
        -Dwith_ipsepcola=OFF
        # Language bindings are not used; Graphviz turns them on when it finds SWIG.
        -DENABLE_SWIG=OFF
        -DENABLE_TCL=OFF
        -DCMAKE_DISABLE_FIND_PACKAGE_ZLIB=ON
        -DCMAKE_DISABLE_FIND_PACKAGE_GTS=ON
        -DCMAKE_DISABLE_FIND_PACKAGE_LTDL=ON
    BUILD_COMMAND ${CMAKE_COMMAND} --build ${_build} --target gvc cgraph gvplugin_dot_layout
    BUILD_BYPRODUCTS ${_libraries}
    INSTALL_COMMAND "")

# The headers, laid out as <graphviz/...> like an installation.
set(_include ${CMAKE_BINARY_DIR}/graphviz-include)
foreach(_header cgraph/cgraph.h gvc/gvc.h gvc/gvcext.h gvc/gvplugin.h gvc/gvcommon.h
        common/types.h common/geom.h common/arith.h common/textspan.h common/usershape.h
        common/color.h cdt/cdt.h pathplan/pathplan.h pathplan/pathgeom.h)
    if(EXISTS ${graphviz_source_SOURCE_DIR}/lib/${_header})
        get_filename_component(_name ${_header} NAME)
        configure_file(${graphviz_source_SOURCE_DIR}/lib/${_header} ${_include}/graphviz/${_name} COPYONLY)
    endif()
endforeach()

add_library(vellum_graphviz INTERFACE)
add_dependencies(vellum_graphviz vellum_graphviz_build)
# _build provides graphviz_version.h, generated at build time.
target_include_directories(vellum_graphviz SYSTEM INTERFACE ${_include} ${_build})
if(MSVC)
    target_link_libraries(vellum_graphviz INTERFACE ${_libraries} EXPAT::EXPAT)
else()
    target_link_libraries(vellum_graphviz INTERFACE
        -Wl,--start-group ${_libraries} -Wl,--end-group EXPAT::EXPAT m)
endif()
target_compile_definitions(vellum_graphviz INTERFACE VELLUM_BUNDLED_GRAPHVIZ)
