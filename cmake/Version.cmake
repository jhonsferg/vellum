# SPDX-License-Identifier: MIT
# The version number of vellum, written nowhere else. Releases pass it in with
# -DVELLUM_VERSION=x.y.z; other builds take the latest v* tag of the checkout.
if(NOT DEFINED VELLUM_VERSION)
  set(_tag "")
  find_package(Git QUIET)
  if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} describe --tags --match "v[0-9]*" --abbrev=0
                    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
                    OUTPUT_VARIABLE _tag OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  endif()
  string(REGEX REPLACE "^v" "" VELLUM_VERSION "${_tag}")
  if(NOT VELLUM_VERSION)
    set(VELLUM_VERSION 0.1.0)  # no tag yet, or sources without history
  endif()
endif()
if(NOT VELLUM_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
  message(FATAL_ERROR "VELLUM_VERSION must be x.y.z, not '${VELLUM_VERSION}'")
endif()
