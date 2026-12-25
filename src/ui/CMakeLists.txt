# SPDX-License-Identifier: MIT

add_library(vellum_ui STATIC
  chrome.cpp
  context_menu.cpp
  find_bar.cpp
  outline_panel.cpp
  style.cpp
  toolbar.cpp
  command_palette.cpp
  custom_menu.cpp
  dialog.cpp
  file_dialog.cpp
)

target_include_directories(vellum_ui PUBLIC
  ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(vellum_ui
  PUBLIC
    vellum_render
    vellum_platform
    vellum_i18n
  PRIVATE
    vellum_compiler_warnings
    vellum_sanitizers
)
