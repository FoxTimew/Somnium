# Renders neutral draw lists; imported asset data stays behind the runtime adapter.
# Camera contracts are testable without a graphics device.
add_library(somnium_renderer STATIC src/renderer.cpp src/camera.cpp src/ui_renderer.cpp)
add_library(somnium::renderer ALIAS somnium_renderer)
target_include_directories(somnium_renderer PUBLIC include)
target_link_libraries(somnium_renderer PUBLIC somnium::core somnium::gpu)
somnium_configure_target(somnium_renderer)
somnium_add_shaders(TARGET somnium_renderer NAME uiVertex
    SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders/ui.vert.hlsl"
    STAGE vertex ENTRYPOINT vsMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
somnium_add_shaders(TARGET somnium_renderer NAME uiFragment
    SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders/ui.frag.hlsl"
    STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
# C++ conventions remain the single source of numeric shader bounds.
set(somnium_conventions "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/core/include/somnium/core/conventions.hpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${somnium_conventions}")
file(STRINGS "${somnium_conventions}" somnium_skin_joints REGEX "kMaxSkinJoints = ")
file(STRINGS "${somnium_conventions}" somnium_skin_epsilon REGEX "kSkinNormalDeterminantTolerance = ")
string(REGEX REPLACE ".*= ([0-9]+).*" "\\1" somnium_skin_joints "${somnium_skin_joints}")
string(REGEX REPLACE ".*= ([0-9e.-]+)F.*" "\\1" somnium_skin_epsilon "${somnium_skin_epsilon}")
somnium_add_shaders(TARGET somnium_renderer NAME modelSkinned
    SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders/model_skinned.vert.hlsl"
    STAGE vertex ENTRYPOINT vsMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders"
    DEFINES "SOMNIUM_SKIN_JOINTS=${somnium_skin_joints}" "SOMNIUM_SKIN_NORMAL_EPSILON=${somnium_skin_epsilon}"
    DEPENDENCIES "${somnium_conventions}")
somnium_add_shaders(TARGET somnium_renderer NAME modelVertex
    SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders/model.vert.hlsl"
    STAGE vertex ENTRYPOINT vsMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
somnium_add_shaders(TARGET somnium_renderer NAME modelFragment
    SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders/model.frag.hlsl"
    STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
somnium_add_shaders(TARGET somnium_renderer NAME modelAmbient
    SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders/model_ambient.frag.hlsl"
    STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
if(SOMNIUM_ENABLE_ITERATION)
    target_sources(somnium_renderer PRIVATE src/shader_reload.cpp)
    target_link_libraries(somnium_renderer PRIVATE nlohmann_json::nlohmann_json)
    somnium_add_shader_program(TARGET somnium_renderer NAME model
        STAGES vertex=modelVertex lambert=modelFragment ambient=modelAmbient skinned=modelSkinned)
    somnium_add_shader_program(TARGET somnium_renderer NAME ui
        STAGES vertex=uiVertex fragment=uiFragment)
endif()
if(BUILD_TESTING)
    somnium_add_test(somnium_renderer_tests tests/camera_tests.cpp renderer)
    if(SOMNIUM_ENABLE_ITERATION)
        somnium_add_shaders(TARGET somnium_renderer NAME reloadUiGreen
            SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders/reload_ui.frag.hlsl"
            STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
        somnium_add_shaders(TARGET somnium_renderer NAME reloadUiLayout
            SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders/reload_ui.frag.hlsl" DEFINES RELOAD_LAYOUT=1
            STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
        target_sources(somnium_renderer_tests PRIVATE tests/shader_reload_tests.cpp)
        target_include_directories(somnium_renderer_tests PRIVATE src)
        target_link_libraries(somnium_renderer_tests PRIVATE nlohmann_json::nlohmann_json)
        math(EXPR somnium_incompatible_skin_joints "${somnium_skin_joints} - 1")
        somnium_add_shaders(TARGET somnium_renderer NAME reloadSkinLayout
            SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders/model_skinned.vert.hlsl"
            STAGE vertex ENTRYPOINT vsMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders"
            DEFINES "SOMNIUM_SKIN_JOINTS=${somnium_incompatible_skin_joints}"
                "SOMNIUM_SKIN_NORMAL_EPSILON=${somnium_skin_epsilon}"
            DEPENDENCIES "${somnium_conventions}")
        somnium_add_shaders(TARGET somnium_renderer NAME reloadRed
            SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders/reload_red.frag.hlsl"
            STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
        somnium_add_shaders(TARGET somnium_renderer NAME reloadRedAmbient
            SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders/reload_red.frag.hlsl" DEFINES RELOAD_AMBIENT=1
            STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
        somnium_add_shaders(TARGET somnium_renderer NAME reloadLayout
            SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tests/shaders/reload_layout.frag.hlsl"
            STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/renderer/shaders")
    endif()
endif()
