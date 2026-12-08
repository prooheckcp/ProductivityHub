# One test executable per module. Add *.cpp files under tests/<module>/; they are
# picked up automatically. tests/main.cpp holds the doctest main.
foreach(mod core net)
  file(GLOB_RECURSE T_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${mod}/*.cpp)
  if(mod STREQUAL "core")
    file(GLOB_RECURSE G_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/golden/*.cpp)
    list(APPEND T_SRCS ${G_SRCS})
  endif()
  add_executable(${mod}_tests ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp ${T_SRCS})
  target_link_libraries(${mod}_tests PRIVATE shiba_${mod} shiba::doctest)
  target_compile_definitions(${mod}_tests PRIVATE SHIBA_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME ${mod}_tests COMMAND ${mod}_tests)
endforeach()
target_link_libraries(net_tests PRIVATE shiba::httplib)
