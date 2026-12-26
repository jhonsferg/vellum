# SPDX-License-Identifier: MIT

# Library for app utility code (DocumentTab, RecentFiles) that doesn't
# depend on GPU/SDL — testable without a display server.
find_package(Threads REQUIRED)

include(FetchContent)
# TOML, the format of the settings, the session and the recent files. Header only.
FetchContent_Declare(
  tomlplusplus
  GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
  GIT_TAG 30172438cee64926dc41fdd9c11fb3ba5b2ba9de # v3.4.0
  SYSTEM)
FetchContent_MakeAvailable(tomlplusplus)

add_library(vellum_app_utils STATIC
  document_tab.cpp
  recent_files.cpp
  links.cpp
  file_io.cpp
  recovery.cpp
  session.cpp
  config.cpp
  config_manager.cpp
  legacy.cpp
  export.cpp
  file_tree.cpp
  worker.cpp
)

target_include_directories(vellum_app_utils PUBLIC
  ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(vellum_app_utils
  PUBLIC
    vellum_editor
    vellum_render
    vellum_mdcore
    vellum_i18n
    Threads::Threads
  PRIVATE
    tomlplusplus::tomlplusplus
    vellum_compiler_warnings
    vellum_sanitizers
)

add_executable(vellum
  main.cpp
  application.cpp
  application_config.cpp
  application_diagram.cpp
  application_draw.cpp
  application_edit.cpp
  application_commands.cpp
  application_split.cpp
  application_media.cpp
  application_tools.cpp
  application_export.cpp
  application_files.cpp
  application_find.cpp
  application_input.cpp
  application_outline.cpp
  application_tabs.cpp
)

# The About box shows it.
set_source_files_properties(application_edit.cpp PROPERTIES
  COMPILE_DEFINITIONS VELLUM_VERSION="${PROJECT_VERSION}")
if(VELLUM_ENABLE_SCRIPTING)
  target_sources(vellum PRIVATE script.cpp application_script.cpp)
  target_compile_definitions(vellum PRIVATE VELLUM_ENABLE_SCRIPTING=1)
endif()

target_include_directories(vellum PRIVATE
  ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(vellum
  PRIVATE
    vellum_app_utils
    vellum_ui
    vellum_editor
    vellum_platform
    vellum_render
    vellum_compiler_warnings
    vellum_sanitizers
)

if(WIN32)
  target_sources(vellum PRIVATE
    ${CMAKE_SOURCE_DIR}/packaging/windows/vellum.rc
    ${CMAKE_SOURCE_DIR}/packaging/windows/vellum.manifest)
  # No console window; the entry point is still main().
  set_target_properties(vellum PROPERTIES WIN32_EXECUTABLE ON)
  if(MSVC)
    target_link_options(vellum PRIVATE /ENTRY:mainCRTStartup)
  endif()
endif()

# The fonts travel next to the executable, also in the build tree.
add_custom_command(TARGET vellum POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_SOURCE_DIR}/assets/fonts $<TARGET_FILE_DIR:vellum>/fonts
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_SOURCE_DIR}/assets/dictionaries $<TARGET_FILE_DIR:vellum>/dictionaries
  VERBATIM)
