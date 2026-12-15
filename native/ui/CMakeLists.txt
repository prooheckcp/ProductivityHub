shiba_module(shiba_ui PUBLIC_DEPS shiba_core shiba_platform shiba_net imgui implot
  DEPS md4c shiba::stb shiba::nanosvg shiba::miniaudio pdfium)
target_compile_definitions(shiba_ui PRIVATE SHIBA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")

# Cloud configuration (Supabase, Google) baked in at build time; the generated
# header stays in the build directory (see cmake/BuildConfig.cmake).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildConfig.cmake)
target_include_directories(shiba_ui PRIVATE ${SHIBA_BUILD_CONFIG_DIR})
