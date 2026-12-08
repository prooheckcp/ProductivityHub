shiba_module(shiba_net PUBLIC_DEPS shiba_core DEPS shiba_curl shiba::httplib)
if(WIN32)
  target_link_libraries(shiba_net PRIVATE ws2_32)
endif()
