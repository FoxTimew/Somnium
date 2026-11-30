# Isolated phase 6 proof; no engine or game objects are compiled here.
# Font rasterization and HLSL compilation run offline, before the GPU executable.
cmake_minimum_required(VERSION 3.28)
project(SomniumUiSpike LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "Apple libc++ minimum")
get_filename_component(SOMNIUM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE CACHE)
include("${SOMNIUM_ROOT}/cmake/CPM.cmake")
CPMAddPackage(NAME SDL GITHUB_REPOSITORY libsdl-org/SDL GIT_TAG release-3.4.18
    SYSTEM YES EXCLUDE_FROM_ALL YES OPTIONS "SDL_SHARED OFF" "SDL_STATIC ON"
    "SDL_TEST_LIBRARY OFF" "SDL_TESTS OFF" "SDL_EXAMPLES OFF" "SDL_INSTALL OFF")
CPMAddPackage(NAME json GITHUB_REPOSITORY nlohmann/json GIT_TAG v3.12.0
    SYSTEM YES EXCLUDE_FROM_ALL YES OPTIONS "JSON_BuildTests OFF" "JSON_Install OFF" "JSON_SystemInclude ON")
CPMAddPackage(NAME stb GITHUB_REPOSITORY nothings/stb
    GIT_TAG a7d4c2175630e1ea5b6f8dd00ab96fed0b97b96d DOWNLOAD_ONLY YES)
include("${SOMNIUM_ROOT}/cmake/Warnings.cmake")
include("${SOMNIUM_ROOT}/cmake/Shaders.cmake")
add_executable(spike_font_bake font_bake.cpp)
target_include_directories(spike_font_bake SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_link_libraries(spike_font_bake PRIVATE nlohmann_json::nlohmann_json)
somnium_warnings(spike_font_bake)
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/atlas/atlas.r8" "${CMAKE_BINARY_DIR}/atlas/metrics.json"
    COMMAND spike_font_bake "${CMAKE_CURRENT_SOURCE_DIR}/fonts/NotoSans-Regular.ttf"
        "${CMAKE_CURRENT_SOURCE_DIR}/spec.json" "${CMAKE_BINARY_DIR}/atlas"
    DEPENDS spike_font_bake fonts/NotoSans-Regular.ttf spec.json VERBATIM)
add_custom_target(spike_atlas ALL DEPENDS "${CMAKE_BINARY_DIR}/atlas/atlas.r8" "${CMAKE_BINARY_DIR}/atlas/metrics.json")
add_executable(spike_ui render.cpp)
target_link_libraries(spike_ui PRIVATE SDL3::SDL3 nlohmann_json::nlohmann_json)
somnium_warnings(spike_ui)
somnium_add_shaders(TARGET spike_ui NAME uiVertex SOURCE ui.hlsl
    STAGE vertex ENTRYPOINT vsMain INCLUDE_DIRECTORY .)
somnium_add_shaders(TARGET spike_ui NAME uiFragment SOURCE ui.hlsl
    STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY .)
