# Third-party dependencies, pinned to exact versions.
#
# Sources are fetched once into native/third_party/<name> and shared by every
# build directory. After the first successful fetch a marker file is written and
# later configures point FetchContent straight at the folder, so several build
# directories (parallel agents, CI matrix jobs) can configure at the same time
# without racing on downloads or git checkouts.
include(FetchContent)

set(SHIBA_DEPS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party CACHE PATH "Shared dependency source folder")
set(FETCHCONTENT_QUIET ON)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

macro(shiba_dep name)
  string(TOUPPER ${name} _upper)
  set(_dir ${SHIBA_DEPS_DIR}/${name})
  if(EXISTS ${_dir}/.shiba-populated)
    set(FETCHCONTENT_SOURCE_DIR_${_upper} ${_dir})
  endif()
  FetchContent_Declare(${name} SOURCE_DIR ${_dir} ${ARGN})
endmacro()

macro(shiba_mark_populated name)
  if(NOT EXISTS ${SHIBA_DEPS_DIR}/${name}/.shiba-populated)
    file(WRITE ${SHIBA_DEPS_DIR}/${name}/.shiba-populated "")
  endif()
endmacro()

# ---- Declarations ------------------------------------------------------------

shiba_dep(sdl3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG release-3.4.22 GIT_SHALLOW TRUE)
shiba_dep(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.93.1 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
shiba_dep(implot GIT_REPOSITORY https://github.com/epezent/implot.git GIT_TAG 72de27832d1e SOURCE_SUBDIR _none)
shiba_dep(freetype GIT_REPOSITORY https://github.com/freetype/freetype.git GIT_TAG VER-2-15-0 GIT_SHALLOW TRUE)
shiba_dep(sqlite URL https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip
  URL_HASH SHA3_256=d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214 SOURCE_SUBDIR _none)
shiba_dep(nlohmann_json URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz SOURCE_SUBDIR _none)
shiba_dep(httplib GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git GIT_TAG v0.70.0 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
shiba_dep(md4c GIT_REPOSITORY https://github.com/mity/md4c.git GIT_TAG release-0.5.3 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
shiba_dep(stb GIT_REPOSITORY https://github.com/nothings/stb.git GIT_TAG 6b5799bae8a1 SOURCE_SUBDIR _none)
shiba_dep(nanosvg GIT_REPOSITORY https://github.com/memononen/nanosvg.git GIT_TAG 239e102ec2c6 SOURCE_SUBDIR _none)
shiba_dep(miniaudio GIT_REPOSITORY https://github.com/mackron/miniaudio.git GIT_TAG 0.11.26 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
shiba_dep(doctest GIT_REPOSITORY https://github.com/doctest/doctest.git GIT_TAG v2.5.3 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)

set(_pdfium_base https://github.com/bblanchon/pdfium-binaries/releases/download/chromium%2F8193)
if(APPLE)
  set(_pdfium_pkg pdfium-mac-univ.tgz)
elseif(WIN32)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
    set(_pdfium_pkg pdfium-win-arm64.tgz)
  else()
    set(_pdfium_pkg pdfium-win-x64.tgz)
  endif()
else()
  set(_pdfium_pkg pdfium-linux-x64.tgz)
endif()
string(REPLACE ".tgz" "" _pdfium_name ${_pdfium_pkg})
string(REPLACE "-" "_" _pdfium_name ${_pdfium_name})
shiba_dep(${_pdfium_name} URL ${_pdfium_base}/${_pdfium_pkg} SOURCE_SUBDIR _none)

# ---- SDL3 --------------------------------------------------------------------

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)

# ---- FreeType (no optional codecs: fonts only) --------------------------------

set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(sdl3 freetype imgui implot sqlite nlohmann_json httplib md4c stb nanosvg miniaudio doctest ${_pdfium_name})
foreach(dep sdl3 freetype imgui implot sqlite nlohmann_json httplib md4c stb nanosvg miniaudio doctest ${_pdfium_name})
  shiba_mark_populated(${dep})
endforeach()

# ---- Dear ImGui (+ SDL3 platform/renderer backends, FreeType rasteriser) ------

set(IMGUI_DIR ${SHIBA_DEPS_DIR}/imgui)
add_library(imgui STATIC
  ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp ${IMGUI_DIR}/imgui_demo.cpp
  ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp
  ${IMGUI_DIR}/misc/freetype/imgui_freetype.cpp ${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends ${IMGUI_DIR}/misc/freetype ${IMGUI_DIR}/misc/cpp)
target_compile_definitions(imgui PUBLIC IMGUI_ENABLE_FREETYPE IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_USE_WCHAR32)
target_link_libraries(imgui PUBLIC SDL3::SDL3-static freetype)

set(IMPLOT_DIR ${SHIBA_DEPS_DIR}/implot)
add_library(implot STATIC ${IMPLOT_DIR}/implot.cpp ${IMPLOT_DIR}/implot_items.cpp)
target_include_directories(implot PUBLIC ${IMPLOT_DIR})
target_link_libraries(implot PUBLIC imgui)

# ---- SQLite -------------------------------------------------------------------

set(SQLITE_DIR ${SHIBA_DEPS_DIR}/sqlite)
add_library(sqlite3 STATIC ${SQLITE_DIR}/sqlite3.c)
target_include_directories(sqlite3 PUBLIC ${SQLITE_DIR})
target_compile_definitions(sqlite3 PRIVATE SQLITE_THREADSAFE=1 SQLITE_DQS=0 SQLITE_DEFAULT_WAL_SYNCHRONOUS=1
  SQLITE_OMIT_DEPRECATED SQLITE_ENABLE_JSON1)
if(UNIX)
  target_link_libraries(sqlite3 PRIVATE ${CMAKE_DL_LIBS})
  find_package(Threads REQUIRED)
  target_link_libraries(sqlite3 PRIVATE Threads::Threads)
endif()

# ---- Header-only and small C libraries ------------------------------------------

add_library(nlohmann_json_iface INTERFACE)
target_include_directories(nlohmann_json_iface INTERFACE ${SHIBA_DEPS_DIR}/nlohmann_json/include)
add_library(shiba::json ALIAS nlohmann_json_iface)

add_library(httplib_iface INTERFACE)
target_include_directories(httplib_iface INTERFACE ${SHIBA_DEPS_DIR}/httplib)
add_library(shiba::httplib ALIAS httplib_iface)

add_library(md4c STATIC ${SHIBA_DEPS_DIR}/md4c/src/md4c.c)
target_include_directories(md4c PUBLIC ${SHIBA_DEPS_DIR}/md4c/src)

add_library(stb_iface INTERFACE)
target_include_directories(stb_iface INTERFACE ${SHIBA_DEPS_DIR}/stb)
add_library(shiba::stb ALIAS stb_iface)

add_library(nanosvg_iface INTERFACE)
target_include_directories(nanosvg_iface INTERFACE ${SHIBA_DEPS_DIR}/nanosvg/src)
add_library(shiba::nanosvg ALIAS nanosvg_iface)

add_library(miniaudio_iface INTERFACE)
target_include_directories(miniaudio_iface INTERFACE ${SHIBA_DEPS_DIR}/miniaudio)
add_library(shiba::miniaudio ALIAS miniaudio_iface)

add_library(doctest_iface INTERFACE)
target_include_directories(doctest_iface INTERFACE ${SHIBA_DEPS_DIR}/doctest)
add_library(shiba::doctest ALIAS doctest_iface)

# ---- PDFium (prebuilt shared library) --------------------------------------------

set(PDFIUM_DIR ${SHIBA_DEPS_DIR}/${_pdfium_name})
add_library(pdfium SHARED IMPORTED GLOBAL)
target_include_directories(pdfium INTERFACE ${PDFIUM_DIR}/include)
if(APPLE)
  set_target_properties(pdfium PROPERTIES IMPORTED_LOCATION ${PDFIUM_DIR}/lib/libpdfium.dylib)
elseif(WIN32)
  set_target_properties(pdfium PROPERTIES IMPORTED_LOCATION ${PDFIUM_DIR}/bin/pdfium.dll
                                          IMPORTED_IMPLIB ${PDFIUM_DIR}/lib/pdfium.dll.lib)
else()
  set_target_properties(pdfium PROPERTIES IMPORTED_LOCATION ${PDFIUM_DIR}/lib/libpdfium.so)
endif()
set(SHIBA_PDFIUM_RUNTIME $<TARGET_FILE:pdfium> CACHE INTERNAL "")

# ---- libcurl ---------------------------------------------------------------------
# macOS and Linux ship libcurl; Windows builds it from source against Schannel.

if(NOT WIN32)
  find_package(CURL REQUIRED)
  add_library(shiba_curl INTERFACE)
  target_link_libraries(shiba_curl INTERFACE CURL::libcurl)
else()
  shiba_dep(curl GIT_REPOSITORY https://github.com/curl/curl.git GIT_TAG curl-8_23_0 GIT_SHALLOW TRUE)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
  set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(CURL_USE_SCHANNEL ON CACHE BOOL "" FORCE)
  set(CURL_USE_LIBPSL OFF CACHE BOOL "" FORCE)
  set(CURL_USE_LIBSSH2 OFF CACHE BOOL "" FORCE)
  set(CURL_ZLIB OFF CACHE STRING "" FORCE)
  set(CURL_BROTLI OFF CACHE STRING "" FORCE)
  set(CURL_ZSTD OFF CACHE STRING "" FORCE)
  set(USE_NGHTTP2 OFF CACHE BOOL "" FORCE)
  set(USE_LIBIDN2 OFF CACHE BOOL "" FORCE)
  set(CURL_DISABLE_LDAP ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(curl)
  shiba_mark_populated(curl)
  add_library(shiba_curl INTERFACE)
  target_link_libraries(shiba_curl INTERFACE CURL::libcurl)
endif()
