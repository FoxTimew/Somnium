# Owns GPU resources; the offscreen executable is driven explicitly by D5, not skipped in CTest.
# CPU manifest contracts use doctest independently of device availability.
add_library(somnium_gpu STATIC src/device.cpp src/shader_data.cpp)
add_library(somnium::gpu ALIAS somnium_gpu)
target_include_directories(somnium_gpu PUBLIC include PRIVATE private "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/platform/private")
target_link_libraries(somnium_gpu PUBLIC somnium::core somnium::platform PRIVATE SDL3::SDL3 nlohmann_json::nlohmann_json)
somnium_configure_target(somnium_gpu)
if(BUILD_TESTING)
    somnium_add_test(somnium_gpu_tests tests/shader_tests.cpp gpu)
    target_include_directories(somnium_gpu_tests PRIVATE src)
    target_link_libraries(somnium_gpu_tests PRIVATE nlohmann_json::nlohmann_json)
    add_executable(somnium_gpu_offscreen tests/offscreen.cpp tests/extensions.cpp tests/composition.cpp)
    target_link_libraries(somnium_gpu_offscreen PRIVATE somnium::gpu SDL3::SDL3 nlohmann_json::nlohmann_json)
    target_compile_definitions(somnium_gpu_offscreen PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
    somnium_configure_target(somnium_gpu_offscreen)
    add_executable(somnium_gpu_capabilities tests/capabilities.cpp)
    target_link_libraries(somnium_gpu_capabilities PRIVATE somnium::gpu nlohmann_json::nlohmann_json)
    somnium_configure_target(somnium_gpu_capabilities)
    somnium_add_shaders(TARGET somnium_gpu_offscreen NAME extensionsVertex
        SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders/extensions.vert.hlsl"
        STAGE vertex ENTRYPOINT vsMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
    somnium_add_shaders(TARGET somnium_gpu_offscreen NAME extensionsFragment
        SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders/extensions.frag.hlsl"
        STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
    somnium_add_shaders(TARGET somnium_gpu_offscreen NAME compositionFragment
        SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders/composition.frag.hlsl"
        STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
    somnium_add_shaders(TARGET somnium_gpu_offscreen NAME d5Vertex
        SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/gpu/tests/shaders/passthrough.vert.hlsl"
        STAGE vertex ENTRYPOINT vsMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
    somnium_add_shaders(TARGET somnium_gpu_offscreen NAME d5Fragment
        SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/gpu/tests/shaders/textured.frag.hlsl"
        STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
    add_test(NAME somnium_gpu_comparison_tests COMMAND "${Python3_EXECUTABLE}"
        "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/gpu/test_compare.py")
endif()
