# SPDX-License-Identifier: MIT
# Windows installer (NSIS) and portable zip: `cpack` in the build folder.
set(CPACK_PACKAGE_NAME "vellum")
set(CPACK_PACKAGE_VENDOR "vellum")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Visor y editor de Markdown nativo")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "vellum")
set(CPACK_PACKAGE_FILE_NAME "vellum-${PROJECT_VERSION}-windows-x64")
# Only what belongs to vellum, not the install rules of the dependencies.
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};vellum;vellum;/")
configure_file(${CMAKE_SOURCE_DIR}/LICENSE ${CMAKE_BINARY_DIR}/LICENSE.txt COPYONLY)
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_BINARY_DIR}/LICENSE.txt")
set(CPACK_PACKAGE_EXECUTABLES "vellum" "vellum")
# The executable is at the top of the folder, not in bin/ as CPack assumes.
set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
set(CPACK_NSIS_DISPLAY_NAME "vellum")
set(CPACK_NSIS_PACKAGE_NAME "vellum")
set(CPACK_NSIS_INSTALLED_ICON_NAME "vellum.exe")
set(CPACK_NSIS_MUI_ICON "${CMAKE_SOURCE_DIR}/packaging/windows/vellum.ico")
set(CPACK_NSIS_MUI_UNIICON "${CMAKE_SOURCE_DIR}/packaging/windows/vellum.ico")
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
# For Markdown files vellum adds "Open with Vellum" to the context menu and a
# place in the "Open with" list, without changing anybody's default program.
# On Windows 11 the entry is under "Show more options": the first menu only takes
# packaged extensions.
set(install_commands [=[
  WriteRegStr HKLM 'Software\Classes\vellum.md' '' 'Documento Markdown'
  WriteRegStr HKLM 'Software\Classes\vellum.md\DefaultIcon' '' '$INSTDIR\vellum.exe,0'
  WriteRegStr HKLM 'Software\Classes\vellum.md\shell\open\command' '' '"$INSTDIR\vellum.exe" "%1"'
]=])
set(uninstall_commands [=[
  DeleteRegKey HKLM 'Software\Classes\vellum.md'
]=])
foreach(ext .md .markdown .mdown .mkd)
  set(menu "Software\\Classes\\SystemFileAssociations\\${ext}\\shell\\OpenWithVellum")
  string(APPEND install_commands
    "  WriteRegStr HKLM 'Software\\Classes\\${ext}\\OpenWithProgids' 'vellum.md' ''\n"
    "  WriteRegStr HKLM '${menu}' 'MUIVerb' '@$INSTDIR\\vellum.exe,-101'\n"
    "  WriteRegStr HKLM '${menu}' 'Icon' '$INSTDIR\\vellum.exe,0'\n"
    "  WriteRegStr HKLM '${menu}\\command' '' '\"$INSTDIR\\vellum.exe\" \"%1\"'\n")
  string(APPEND uninstall_commands
    "  DeleteRegValue HKLM 'Software\\Classes\\${ext}\\OpenWithProgids' 'vellum.md'\n"
    "  DeleteRegKey HKLM '${menu}'\n")
endforeach()
# Tells Explorer to read the associations again.
set(refresh "  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'\n")
set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS "${install_commands}${refresh}")
set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS "${uninstall_commands}${refresh}")
set(CPACK_GENERATOR "NSIS;ZIP")
# Escape the values in CPackConfig.cmake: the registry paths have backslashes.
set(CPACK_VERBATIM_VARIABLES TRUE)
include(CPack)
