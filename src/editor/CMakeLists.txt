# SPDX-License-Identifier: MIT

add_library(vellum_editor STATIC
  text_buffer.cpp
  cursor.cpp
  undo_stack.cpp
  search.cpp
  outline.cpp
  text_ops.cpp
  format.cpp
  table.cpp
  folder_search.cpp
  spelling.cpp
  preprocess.cpp
)

target_include_directories(vellum_editor PUBLIC
  ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(vellum_editor
  PRIVATE
    vellum_compiler_warnings
    vellum_sanitizers
    vellum_hunspell
    vellum_i18n
)
