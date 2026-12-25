# SPDX-License-Identifier: MIT
#
# INTERFACE target with strict warnings. Usage:
#   target_link_libraries(my_target PRIVATE vellum_compiler_warnings)

add_library(vellum_compiler_warnings INTERFACE)

if(MSVC)
    # clang-cl and cl: for them -Wall means every existing warning.
    target_compile_options(vellum_compiler_warnings INTERFACE /W4)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" OR CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(vellum_compiler_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wconversion
        -Wsign-conversion
    )
endif()
