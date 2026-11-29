# Isolated phase 5 experiments: no engine or gameplay objects are linked.
# The source pins and offline shader compiler are the project's existing ones.
cmake_minimum_required(VERSION 3.28)
project(SomniumContentSpikes LANGUAGES C CXX)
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
include("${SOMNIUM_ROOT}/cmake/Warnings.cmake")
include("${SOMNIUM_ROOT}/cmake/Shaders.cmake")
foreach(name palette audio)
    add_executable(spike_${name} ${name}.cpp)
    target_link_libraries(spike_${name} PRIVATE SDL3::SDL3 nlohmann_json::nlohmann_json)
    somnium_warnings(spike_${name})
endforeach()
somnium_add_shaders(TARGET spike_palette NAME paletteVertex SOURCE palette.hlsl
    STAGE vertex ENTRYPOINT vsMain INCLUDE_DIRECTORY .)
somnium_add_shaders(TARGET spike_palette NAME paletteFragment SOURCE palette.hlsl
    STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY .)
