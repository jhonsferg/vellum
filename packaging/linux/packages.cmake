# SPDX-License-Identifier: MIT
# .deb and .rpm packages: `cpack -G DEB` or `cpack -G RPM` in the build folder,
# configured with CMAKE_INSTALL_PREFIX=/usr. See build-package.sh.
set(CPACK_PACKAGE_NAME "vellum")
set(CPACK_PACKAGE_VENDOR "vellum")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native Markdown viewer and editor drawn by the GPU")
set(CPACK_PACKAGE_CONTACT "https://github.com/jhonsferg/vellum/issues")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
# Only what belongs to vellum, not the install rules of the dependencies.
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};vellum;vellum;/")
set(CPACK_STRIP_FILES ON)

# The libraries the executable links are found by each packaging tool.
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "mesa-vulkan-drivers")
set(CPACK_DEBIAN_PACKAGE_SECTION "editors")
set(CPACK_RPM_PACKAGE_LICENSE "MIT AND EPL-2.0 AND OFL-1.1 AND MPL-1.1 AND MPL-2.0")
set(CPACK_RPM_PACKAGE_SUGGESTS "mesa-vulkan-drivers")
# Folders that belong to the system, not to this package.
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/share/applications /usr/share/icons /usr/share/icons/hicolor
    /usr/share/icons/hicolor/scalable /usr/share/icons/hicolor/scalable/apps
    /usr/share/mime /usr/share/mime/packages /usr/share/kio /usr/share/kio/servicemenus
    /usr/share/nemo /usr/share/nemo/actions /usr/share/nautilus-python
    /usr/share/nautilus-python/extensions /usr/share/caja-python
    /usr/share/caja-python/extensions /usr/share/file-manager /usr/share/file-manager/actions
    /usr/share/licenses)
set(CPACK_VERBATIM_VARIABLES TRUE)
include(CPack)
