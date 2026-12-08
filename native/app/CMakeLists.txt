file(GLOB_RECURSE APP_SRCS_ALL CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/*.mm)
# Same folder convention as shiba_module: src/mac, src/win, src/linux build only
# there; src/posix builds everywhere but Windows.
set(APP_SRCS "")
foreach(f ${APP_SRCS_ALL})
  if(f MATCHES "/mac/" AND NOT APPLE)
    continue()
  elseif(f MATCHES "/win/" AND NOT WIN32)
    continue()
  elseif(f MATCHES "/linux/" AND (WIN32 OR APPLE))
    continue()
  elseif(f MATCHES "/posix/" AND WIN32)
    continue()
  endif()
  list(APPEND APP_SRCS ${f})
endforeach()
if(APPLE)
  # Development bundles get their own identity and do not claim the shibatrack://
  # scheme, so macOS keeps routing sign-in links and keychain items to the
  # installed app. Packaging turns SHIBA_RELEASE_IDENTITY on.
  if(SHIBA_RELEASE_IDENTITY)
    set(SHIBA_BUNDLE_ID com.shibatracker.app)
    set(SHIBA_PLIST_URL_TYPES "  <key>CFBundleURLTypes</key>
  <array>
    <dict>
      <key>CFBundleURLName</key>
      <string>com.shibatracker.app.auth</string>
      <key>CFBundleURLSchemes</key>
      <array>
        <string>shibatrack</string>
      </array>
    </dict>
  </array>
")
  else()
    set(SHIBA_BUNDLE_ID com.shibatracker.app.dev)
    set(SHIBA_PLIST_URL_TYPES "")
  endif()
  add_executable(ShibaTrack MACOSX_BUNDLE ${APP_SRCS})
  set_target_properties(ShibaTrack PROPERTIES
    OUTPUT_NAME "Shiba Track"
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER ${SHIBA_BUNDLE_ID}
    MACOSX_BUNDLE_BUNDLE_NAME "Shiba Track"
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
elseif(WIN32)
  add_executable(ShibaTrack WIN32 ${APP_SRCS})
else()
  add_executable(ShibaTrack ${APP_SRCS})
endif()
# shiba_ui is linked whole so screens that register themselves with
# SHIBA_SCREEN(...) from their own file are not dropped by the linker.
target_link_libraries(ShibaTrack PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,shiba_ui>" shiba_net shiba_platform shiba_core)
# UI-side glue the engine calls (alarm sound): shiba_ui sources, app-only headers.
target_include_directories(ShibaTrack PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/ui/src/engine_glue)
if(APPLE)
  target_link_libraries(ShibaTrack PRIVATE "-framework AppKit")
  set_source_files_properties(${APP_SRCS} PROPERTIES COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
endif()
if(MSVC)
  target_compile_options(ShibaTrack PRIVATE /W4 /utf-8)
else()
  target_compile_options(ShibaTrack PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
target_compile_definitions(ShibaTrack PRIVATE SHIBA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")
# Ship the PDFium runtime next to the executable (inside Frameworks/ on macOS).
if(APPLE)
  add_custom_command(TARGET ShibaTrack POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_BUNDLE_CONTENT_DIR:ShibaTrack>/Frameworks
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:pdfium> $<TARGET_BUNDLE_CONTENT_DIR:ShibaTrack>/Frameworks/
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_BUNDLE_CONTENT_DIR:ShibaTrack>/Resources/assets)
  set_target_properties(ShibaTrack PROPERTIES BUILD_RPATH "@executable_path/../Frameworks" INSTALL_RPATH "@executable_path/../Frameworks")
else()
  add_custom_command(TARGET ShibaTrack POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:pdfium> $<TARGET_FILE_DIR:ShibaTrack>/
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:ShibaTrack>/assets)
  if(UNIX)
    set_target_properties(ShibaTrack PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
  endif()
endif()

# ---- app_tests: the engine (trackers, watchers, heartbeat wiring) without the UI ----
# engine.cpp plus the alarm-sound glue, linked against core/platform/net only, so
# the tests run headless and do not need shiba_ui.
file(GLOB APP_TEST_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
if(APP_TEST_SRCS)
  add_executable(app_tests ${CMAKE_SOURCE_DIR}/tests/main.cpp ${APP_TEST_SRCS}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/engine.cpp ${CMAKE_SOURCE_DIR}/ui/src/engine_glue/alarm_sound.cpp)
  target_include_directories(app_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/ui/src/engine_glue)
  target_link_libraries(app_tests PRIVATE shiba_net shiba_platform shiba_core SDL3::SDL3-static
    shiba::doctest shiba::httplib)
  if(APPLE)
    target_link_libraries(app_tests PRIVATE "-framework AppKit")
  endif()
  add_test(NAME app_tests COMMAND app_tests)
endif()
