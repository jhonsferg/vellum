# SPDX-License-Identifier: MIT
# Everything of vellum goes into the "vellum" component, so that
# `cmake --install --component vellum` does not pull in the install rules of the
# dependencies.
install(TARGETS vellum RUNTIME DESTINATION ${VELLUM_BIN_DIR} COMPONENT vellum)
if(NOT WIN32)
  install(FILES packaging/vellum.desktop
          DESTINATION ${CMAKE_INSTALL_DATADIR}/applications COMPONENT vellum)
  install(FILES assets/icons/vellum.svg
          DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps COMPONENT vellum)

  # "Open with Vellum" in the context menu of each file manager.
  set(_linux packaging/linux)
  # Dolphin asks service menus outside the system folders to be executable.
  install(PROGRAMS ${_linux}/servicemenu-kde.desktop
          DESTINATION ${CMAKE_INSTALL_DATADIR}/kio/servicemenus
          RENAME vellum.desktop COMPONENT vellum)
  install(FILES ${_linux}/vellum.nemo_action
          DESTINATION ${CMAKE_INSTALL_DATADIR}/nemo/actions COMPONENT vellum)
  install(FILES ${_linux}/nautilus-vellum.py
          DESTINATION ${CMAKE_INSTALL_DATADIR}/nautilus-python/extensions COMPONENT vellum)
  install(FILES ${_linux}/caja-vellum.py
          DESTINATION ${CMAKE_INSTALL_DATADIR}/caja-python/extensions COMPONENT vellum)
  install(FILES ${_linux}/file-manager-action.desktop
          DESTINATION ${CMAKE_INSTALL_DATADIR}/file-manager/actions
          RENAME vellum.desktop COMPONENT vellum)
  install(PROGRAMS ${_linux}/thunar_action.py
          DESTINATION ${VELLUM_BIN_DIR} RENAME vellum-thunar-action COMPONENT vellum)
  install(FILES ${_linux}/vellum-mime.xml
          DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages RENAME vellum.xml COMPONENT vellum)
endif()

# Own fonts, with their license alongside: the executable looks for them here.
install(DIRECTORY assets/fonts/ DESTINATION ${VELLUM_DATA_DIR}/fonts COMPONENT vellum)
install(DIRECTORY assets/dictionaries/
        DESTINATION ${VELLUM_DATA_DIR}/dictionaries COMPONENT vellum)

# Licenses of vellum, of what is linked into the executable and of the fonts.
set(_licenses ${VELLUM_LICENSE_DIR})
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION ${_licenses} COMPONENT vellum)
function(vellum_license file name)
  if(EXISTS "${file}")
    install(FILES "${file}" DESTINATION ${_licenses} RENAME ${name} COMPONENT vellum)
  else()
    # Skia is downloaded at build time: it is not there on the first configure.
    install(CODE "
      if(NOT EXISTS \"${file}\")
        message(FATAL_ERROR \"Falta la licencia ${file}\")
      endif()" COMPONENT vellum)
    install(FILES "${file}" DESTINATION ${_licenses} RENAME ${name} COMPONENT vellum OPTIONAL)
  endif()
endfunction()

foreach(_font inter jetbrains-mono source-serif noto-emoji noto-symbols noto-arabic noto-hebrew
              noto-devanagari noto-bengali noto-thai noto-cjk)
  vellum_license(${CMAKE_SOURCE_DIR}/assets/fonts/${_font}/OFL.txt OFL.${_font})
endforeach()
vellum_license(${CMAKE_SOURCE_DIR}/third_party/skia/LICENSE LICENSE.skia)
vellum_license(${hunspell_source_SOURCE_DIR}/COPYING.MPL LICENSE.hunspell)
vellum_license(${CMAKE_SOURCE_DIR}/third_party/md4c/LICENSE.md LICENSE.md4c)
FetchContent_GetProperties(tomlplusplus)
vellum_license(${tomlplusplus_SOURCE_DIR}/LICENSE LICENSE.tomlplusplus)
if(VELLUM_GRAPHVIZ STREQUAL "bundled")
  vellum_license(${graphviz_source_SOURCE_DIR}/LICENSE LICENSE.graphviz)
  # The EPL asks for the changes to be provided.
  install(FILES cmake/patches/graphviz-leaks.patch DESTINATION ${_licenses} COMPONENT vellum)
endif()
if(VELLUM_ENABLE_MATH)
  vellum_license(${microtex_SOURCE_DIR}/LICENSE LICENSE.microtex)
  # Latin Modern Math.
  vellum_license(${CMAKE_SOURCE_DIR}/assets/licenses/GUST-FONT-LICENSE.txt
                 GUST-FONT-LICENSE.txt)
endif()

if(WIN32)
  # The Visual C++ runtime beside the executable: a clean Windows does not have it.
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_COMPONENT vellum)
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${VELLUM_BIN_DIR})
  include(InstallRequiredSystemLibraries)

  install(FILES ${SKIA_SOURCE_DIR}/third_party/externals/icu/common/icudtl.dat
          DESTINATION ${VELLUM_BIN_DIR} COMPONENT vellum)
  # On Windows the copies Skia builds go inside the executable...
  set(_externals ${SKIA_SOURCE_DIR}/third_party/externals)
  foreach(_pair freetype:LICENSE.TXT harfbuzz:COPYING icu:LICENSE libpng:LICENSE zlib:LICENSE
                libjpeg-turbo:LICENSE.md libwebp:COPYING)
    string(REPLACE ":" ";" _pair ${_pair})
    list(GET _pair 0 _name)
    list(GET _pair 1 _file)
    vellum_license(${_externals}/${_name}/${_file} LICENSE.${_name})
  endforeach()
  # ... and those of vcpkg.
  foreach(_port sdl3 curl freetype expat)
    vellum_license(${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/${_port}/copyright
                   LICENSE.vcpkg-${_port})
  endforeach()
endif()
