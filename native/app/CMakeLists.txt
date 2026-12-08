file(GLOB_RECURSE APP_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/*.mm)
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
target_link_libraries(ShibaTrack PRIVATE shiba_ui shiba_net shiba_platform shiba_core)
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
