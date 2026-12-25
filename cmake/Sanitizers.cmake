# SPDX-License-Identifier: MIT
#
# INTERFACE target with ASan/UBSan, enabled with VELLUM_ENABLE_SANITIZERS. The
# target always exists (empty when OFF) so that
# target_link_libraries(... vellum_sanitizers) is valid in every CMakeLists
# without conditionals scattered over the project.

add_library(vellum_sanitizers INTERFACE)

if(VELLUM_ENABLE_SANITIZERS)
    # Skia is built without RTTI: the UBSan vptr check cannot link.
    target_compile_options(vellum_sanitizers INTERFACE
        -fsanitize=address,undefined
        -fno-sanitize=vptr
        -fno-omit-frame-pointer
    )
    target_link_options(vellum_sanitizers INTERFACE
        -fsanitize=address,undefined
        -fno-sanitize=vptr
    )
endif()
