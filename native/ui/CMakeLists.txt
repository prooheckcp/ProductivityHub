shiba_module(shiba_ui PUBLIC_DEPS shiba_core shiba_platform shiba_net imgui implot
  DEPS md4c shiba::stb shiba::nanosvg shiba::miniaudio pdfium)
target_compile_definitions(shiba_ui PRIVATE SHIBA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")
