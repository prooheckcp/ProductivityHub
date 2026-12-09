shiba_module(shiba_platform PUBLIC_DEPS shiba_core)
if(APPLE)
  target_link_libraries(shiba_platform PRIVATE "-framework AppKit" "-framework Foundation" "-framework UserNotifications"
    "-framework Security" "-framework ServiceManagement" "-framework CoreServices" "-framework UniformTypeIdentifiers"
    "-framework CoreGraphics" "-framework CoreText")
elseif(WIN32)
  # windowscodecs: WIC PNG encoding of app icons; gdi32: DeleteObject on the icon bitmap.
  target_link_libraries(shiba_platform PRIVATE shell32 ole32 user32 advapi32 crypt32 shlwapi windowsapp windowscodecs gdi32)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SHIBA_LINUX_DEPS IMPORTED_TARGET x11 libnotify libsecret-1 gio-2.0)
  if(SHIBA_LINUX_DEPS_FOUND)
    target_link_libraries(shiba_platform PRIVATE PkgConfig::SHIBA_LINUX_DEPS)
    target_compile_definitions(shiba_platform PRIVATE SHIBA_HAVE_LINUX_DEPS=1)
  endif()
  # Optional X11 extensions: XShape (overlay click-through) and XScreenSaver
  # (idle time). Each is used only when found.
  pkg_check_modules(SHIBA_XEXT IMPORTED_TARGET xext)
  if(SHIBA_XEXT_FOUND)
    target_link_libraries(shiba_platform PRIVATE PkgConfig::SHIBA_XEXT)
    target_compile_definitions(shiba_platform PRIVATE SHIBA_HAVE_XSHAPE=1)
  endif()
  pkg_check_modules(SHIBA_XSS IMPORTED_TARGET xscrnsaver)
  if(SHIBA_XSS_FOUND)
    target_link_libraries(shiba_platform PRIVATE PkgConfig::SHIBA_XSS)
    target_compile_definitions(shiba_platform PRIVATE SHIBA_HAVE_XSS=1)
  endif()
  find_package(Threads REQUIRED)
  target_link_libraries(shiba_platform PRIVATE Threads::Threads)
endif()

# Temporary home of the platform tests until tests/CMakeLists.txt builds a
# platform_tests executable itself (see the platform agent's report).
if(SHIBA_BUILD_TESTS AND NOT TARGET platform_tests)
  file(GLOB_RECURSE SHIBA_PLATFORM_TEST_SRCS CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/platform/*.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/*.mm)
  if(NOT APPLE)
    list(FILTER SHIBA_PLATFORM_TEST_SRCS EXCLUDE REGEX "\\.mm$")
  endif()
  if(SHIBA_PLATFORM_TEST_SRCS)
    add_executable(platform_tests ${PROJECT_SOURCE_DIR}/tests/main.cpp ${SHIBA_PLATFORM_TEST_SRCS})
    target_link_libraries(platform_tests PRIVATE shiba_platform shiba::doctest)
    # Tests reach the private helpers in src/common.
    target_include_directories(platform_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(APPLE)
      target_link_libraries(platform_tests PRIVATE "-framework AppKit")
      set_source_files_properties(${SHIBA_PLATFORM_TEST_SRCS} PROPERTIES COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
    endif()
    enable_testing()
    add_test(NAME platform_tests COMMAND platform_tests)
  endif()
endif()
