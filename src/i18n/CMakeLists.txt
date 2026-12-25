# SPDX-License-Identifier: MIT
add_library(vellum_i18n STATIC i18n.cpp)
target_include_directories(vellum_i18n PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(vellum_i18n PRIVATE vellum_compiler_warnings vellum_sanitizers)
