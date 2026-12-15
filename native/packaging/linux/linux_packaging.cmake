# Linux install layout and CPack DEB. Included from native/CMakeLists.txt.
#
# Everything the app needs at runtime sits in one folder, because the app finds
# its assets next to the executable (SDL_GetBasePath()) and loads libpdfium.so
# through RPATH=$ORIGIN:
#
#   <prefix>/lib/shiba-track/shiba-track        executable
#   <prefix>/lib/shiba-track/libpdfium.so
#   <prefix>/lib/shiba-track/assets/...
#   <prefix>/bin/shiba-track -> ../lib/shiba-track/shiba-track
#   <prefix>/share/applications/shiba-track.desktop
#   <prefix>/share/icons/hicolor/<N>x<N>/apps/shiba-track.png
#
# The DEB installs with prefix /usr. The AppImage script installs the same
# component into AppDir/usr.
#
# Only the "shiba" component is packaged, so install rules of dependencies
# (if any slip through) never end up in the package.

set(_shiba_pkg_dir ${CMAKE_CURRENT_LIST_DIR})
set(SHIBA_LINUX_APP_DIR lib/shiba-track)

install(TARGETS ShibaTrack RUNTIME DESTINATION ${SHIBA_LINUX_APP_DIR} COMPONENT shiba)
install(FILES $<TARGET_FILE:pdfium> DESTINATION ${SHIBA_LINUX_APP_DIR} COMPONENT shiba)
install(DIRECTORY ${CMAKE_SOURCE_DIR}/assets DESTINATION ${SHIBA_LINUX_APP_DIR} COMPONENT shiba)
install(FILES ${_shiba_pkg_dir}/shiba-track.desktop DESTINATION share/applications COMPONENT shiba)
install(DIRECTORY ${_shiba_pkg_dir}/icons/hicolor DESTINATION share/icons COMPONENT shiba)
# Relative symlink, so it works under any prefix (DEB staging dir, AppDir).
install(CODE "
  set(_bin \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/bin\")
  file(MAKE_DIRECTORY \"\${_bin}\")
  file(CREATE_LINK ../${SHIBA_LINUX_APP_DIR}/shiba-track \"\${_bin}/shiba-track\" SYMBOLIC)
" COMPONENT shiba)

# ---- CPack: DEB ----
set(CPACK_PACKAGE_NAME "shiba-track")
set(CPACK_PACKAGE_VENDOR "Shiba Track")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Productivity tracker: timers, tasks, notes and calendar")
set(CPACK_PACKAGE_CONTACT "Shiba Track")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "shiba-track")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};${PROJECT_NAME};shiba;/")
set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGE_FILE_NAME "shiba-track_${PROJECT_VERSION}_${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_STRIP_FILES ON)

set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
# Runtime library dependencies come from dpkg-shlibdeps; libpdfium.so is our
# own and lives in the app folder.
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# dpkg-shlibdeps runs in the staging dir, so this path is relative to it.
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS "usr/${SHIBA_LINUX_APP_DIR}")
# Loaded at runtime with dlopen (SDL video/audio backends), so shlibdeps does
# not see them: recommend the usual desktop set.
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "libgl1, libasound2t64 | libasound2, libpulse0, libwayland-client0, libxkbcommon0, libxcursor1, libxi6, libxrandr2")
# Refresh menu, icon and URL-handler caches after install/remove.
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA "${_shiba_pkg_dir}/deb/postinst;${_shiba_pkg_dir}/deb/postrm")
set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)

include(CPack)
