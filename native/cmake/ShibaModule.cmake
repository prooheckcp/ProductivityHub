# shiba_module(<name> [DEPS ...] [PUBLIC_DEPS ...])
#
# Creates a static library from every source under <module>/src. Files inside a
# directory named mac/, win/ or linux/ are only compiled on that platform, so
# platform code never needs #ifdef guards and nobody has to edit CMake to add a
# file: drop it in the right folder and re-run CMake.
function(shiba_module name)
  cmake_parse_arguments(ARG "" "" "DEPS;PUBLIC_DEPS" ${ARGN})
  file(GLOB_RECURSE srcs CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.m)
  set(kept "")
  foreach(f ${srcs})
    if(f MATCHES "/mac/" AND NOT APPLE)
      continue()
    elseif(f MATCHES "/win/" AND NOT WIN32)
      continue()
    elseif(f MATCHES "/linux/" AND (WIN32 OR APPLE))
      continue()
    endif()
    list(APPEND kept ${f})
  endforeach()
  if(NOT kept)
    # Keep the target valid while a module is still empty.
    set(stub ${CMAKE_CURRENT_BINARY_DIR}/${name}_empty.cpp)
    file(WRITE ${stub} "// placeholder\n")
    list(APPEND kept ${stub})
  endif()
  add_library(${name} STATIC ${kept})
  target_include_directories(${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_link_libraries(${name} PUBLIC ${ARG_PUBLIC_DEPS} PRIVATE ${ARG_DEPS})
  if(MSVC)
    target_compile_options(${name} PRIVATE /W4 /utf-8 /permissive-)
    target_compile_definitions(${name} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wno-unused-parameter)
  endif()
  if(APPLE)
    set_source_files_properties(${kept} PROPERTIES COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
  endif()
endfunction()
