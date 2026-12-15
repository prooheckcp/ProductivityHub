cmake_minimum_required(VERSION 3.24)
project(ShibaTrack VERSION 2.0.0 LANGUAGES C CXX)

if(APPLE)
  enable_language(OBJC OBJCXX)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SHIBA_BUILD_TESTS "Build unit and golden tests" ON)
option(SHIBA_RELEASE_IDENTITY "Build with the shipping bundle id and URL scheme (packaging only)" OFF)
option(SHIBA_BUILD_APP "Build the GUI application" ON)

# Windows: link the C/C++ runtime statically into every target (SDL, curl,
# FreeType, ours), so the installer does not need the VC++ redistributable.
# pdfium.dll is self-contained.
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Shared compiler cache across every build directory (parallel agents, CI).
find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
  set(CMAKE_C_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
  set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
  set(CMAKE_OBJC_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
  set(CMAKE_OBJCXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
endif()

# Before any add_subdirectory: app/ and platform/ register their own tests
# (app_tests, platform_tests), which ctest only sees if testing is already on.
if(SHIBA_BUILD_TESTS)
  enable_testing()
endif()

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(Dependencies)
include(ShibaModule)

add_subdirectory(core)
add_subdirectory(platform)
add_subdirectory(net)
if(SHIBA_BUILD_APP)
  add_subdirectory(ui)
  add_subdirectory(app)
  # Linux install rules and CPack (DEB); also the layout the AppImage uses.
  # Last, so its CPack config replaces any a dependency generated.
  if(UNIX AND NOT APPLE)
    include(${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/linux_packaging.cmake)
  endif()
endif()
if(SHIBA_BUILD_TESTS)
  add_subdirectory(tests)
endif()
