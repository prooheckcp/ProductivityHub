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
  add_executable(ShibaTrack MACOSX_BUNDLE ${APP_SRCS})
  set_target_properties(ShibaTrack PROPERTIES
    OUTPUT_NAME "Shiba Track"
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER com.shibatracker.app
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
target_include_directories(ShibaTrack PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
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
