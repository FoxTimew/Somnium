# Wires the active subsystems and owns the fixed-step loop.
# Scene extraction supplies interpolated draws and the active camera.
add_library(somnium_runtime STATIC src/engine.cpp src/fixed_step.cpp src/model_rendering.cpp src/scene_rendering.cpp src/scene_audio.cpp src/ui_rendering.cpp src/game_commands.cpp src/play_session.cpp)
add_library(somnium::runtime ALIAS somnium_runtime)
target_include_directories(somnium_runtime PUBLIC include)
target_link_libraries(somnium_runtime PUBLIC somnium::core somnium::input somnium::scene somnium::ui PRIVATE somnium::renderer somnium::platform somnium::gpu somnium::assets somnium::audio)
target_compile_definitions(somnium_runtime PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
somnium_configure_target(somnium_runtime)
if(SOMNIUM_ENABLE_ITERATION)
    target_sources(somnium_runtime PRIVATE src/iteration_session.cpp src/scene_editor.cpp src/edit_session.cpp src/shader_reload.cpp src/gameplay_reload.cpp)
endif()
if(SOMNIUM_ENABLE_DEBUG_UI)
    target_link_libraries(somnium_runtime PRIVATE somnium::debug_ui)
    target_compile_definitions(somnium_runtime PRIVATE SOMNIUM_ENABLE_DEBUG_UI=1)
endif()
if(BUILD_TESTING)
    somnium_add_test(somnium_play_session_tests tests/play_session_tests.cpp runtime)
    target_include_directories(somnium_play_session_tests PRIVATE src)
    add_executable(somnium_ui_offscreen tests/ui_offscreen.cpp "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing/allocation_probe.cpp")
    target_include_directories(somnium_ui_offscreen PRIVATE src "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing")
    target_link_libraries(somnium_ui_offscreen PRIVATE somnium::runtime somnium::renderer somnium::platform SDL3::SDL3 nlohmann_json::nlohmann_json)
    target_compile_definitions(somnium_ui_offscreen PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
    somnium_configure_target(somnium_ui_offscreen)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(ui_allocation_map "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing/allocation_probe.map")
        target_link_options(somnium_ui_offscreen PRIVATE "LINKER:--version-script=${ui_allocation_map}")
        set_property(TARGET somnium_ui_offscreen APPEND PROPERTY LINK_DEPENDS "${ui_allocation_map}")
    endif()
    add_test(NAME somnium_ui_reference_tests COMMAND "${Python3_EXECUTABLE}"
        "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/gpu/ui_reference.py" --products "${CMAKE_BINARY_DIR}/bin/assets/fonts/noto" --verify)
    add_test(NAME somnium_ui_oracle_mutations COMMAND "${Python3_EXECUTABLE}"
        "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/gpu/test_ui_reference.py" --products "${CMAKE_BINARY_DIR}/bin/assets/fonts/noto")
    somnium_add_test(somnium_scene_audio_tests tests/scene_audio_tests.cpp runtime)
    target_include_directories(somnium_scene_audio_tests PRIVATE src
        "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/audio/private" "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/audio/tests")
    target_link_libraries(somnium_scene_audio_tests PRIVATE somnium::audio)
    target_sources(somnium_scene_audio_tests PRIVATE "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing/allocation_probe.cpp")
    target_include_directories(somnium_scene_audio_tests PRIVATE "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(scene_audio_allocation_map "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing/allocation_probe.map")
        target_link_options(somnium_scene_audio_tests PRIVATE "LINKER:--version-script=${scene_audio_allocation_map}")
        set_property(TARGET somnium_scene_audio_tests APPEND PROPERTY LINK_DEPENDS "${scene_audio_allocation_map}")
    endif()
    add_executable(somnium_third_party_offscreen tests/third_party_rig.cpp)
    target_include_directories(somnium_third_party_offscreen PRIVATE src)
    target_link_libraries(somnium_third_party_offscreen PRIVATE somnium::runtime somnium::renderer somnium::platform)
    target_compile_definitions(somnium_third_party_offscreen PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
    somnium_configure_target(somnium_third_party_offscreen)
    add_executable(somnium_skinning_offscreen tests/skinning.cpp "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing/allocation_probe.cpp")
    target_include_directories(somnium_skinning_offscreen PRIVATE src "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing")
    target_link_libraries(somnium_skinning_offscreen PRIVATE somnium::runtime somnium::renderer
        somnium::platform SDL3::SDL3 nlohmann_json::nlohmann_json)
    target_compile_definitions(somnium_skinning_offscreen PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
    somnium_configure_target(somnium_skinning_offscreen)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(somnium_allocation_map "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing/allocation_probe.map")
        target_link_options(somnium_skinning_offscreen PRIVATE "LINKER:--version-script=${somnium_allocation_map}")
        set_property(TARGET somnium_skinning_offscreen APPEND PROPERTY LINK_DEPENDS "${somnium_allocation_map}")
    endif()
    add_test(NAME somnium_skinning_reference_tests COMMAND "${Python3_EXECUTABLE}"
        "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/gpu/skinning_reference.py" --verify)
    if(SOMNIUM_ENABLE_ITERATION)
        somnium_add_test(somnium_editor_mechanism_tests tests/editor_tests.cpp runtime)
        target_include_directories(somnium_editor_mechanism_tests PRIVATE src)
        target_link_libraries(somnium_editor_mechanism_tests PRIVATE somnium::platform)
        add_executable(somnium_audio_lifecycle tests/audio_lifecycle.cpp
            "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/audio/tests/audio_observer.cpp")
        target_include_directories(somnium_audio_lifecycle PRIVATE src
            "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/audio/private" "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/audio/tests")
        target_link_libraries(somnium_audio_lifecycle PRIVATE somnium::runtime somnium::audio somnium::platform SDL3::SDL3)
        target_compile_definitions(somnium_audio_lifecycle PRIVATE SOMNIUM_AUDIO_LIFECYCLE_BUILD="$<CONFIG>")
        somnium_configure_target(somnium_audio_lifecycle)
        set(fixture_variant 0)
        set(fixture_publications)
        foreach(variant game v2 bad_start bad_codec bad_asset bad_abi)
            set(module somnium_fixture_module_${variant})
            add_library(${module} MODULE "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/testing/game_module_fixture.cpp")
            target_link_libraries(${module} PRIVATE somnium::runtime)
            target_include_directories(${module} PRIVATE "${CMAKE_BINARY_DIR}/generated")
            target_compile_definitions(${module} PRIVATE
                SOMNIUM_FIXTURE_GENERATION=${variant} SOMNIUM_FIXTURE_VARIANT=${fixture_variant})
            set_target_properties(${module} PROPERTIES CXX_VISIBILITY_PRESET hidden
                VISIBILITY_INLINES_HIDDEN YES WINDOWS_EXPORT_ALL_SYMBOLS OFF)
            somnium_configure_target(${module})
            set(symbols)
            if(MSVC)
                list(APPEND symbols --symbols "$<TARGET_PDB_FILE:${module}>")
            endif()
            add_custom_target(${module}_publication ALL
                COMMAND "${Python3_EXECUTABLE}" "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/gameplay/publish.py"
                    --binary "$<TARGET_FILE:${module}>" ${symbols}
                    --output "${CMAKE_BINARY_DIR}/bin/fixture-modules/${variant}.json"
                DEPENDS ${module} VERBATIM)
            add_dependencies(somnium_audio_lifecycle ${module}_publication)
            list(APPEND fixture_publications ${module}_publication)
            math(EXPR fixture_variant "${fixture_variant} + 1")
        endforeach()
        add_library(somnium_fixture_missing_symbol MODULE tests/missing_module_symbol.cpp)
        somnium_configure_target(somnium_fixture_missing_symbol)
        add_custom_target(somnium_fixture_missing_symbol_publication ALL
            COMMAND "${Python3_EXECUTABLE}" "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/gameplay/publish.py"
                --binary "$<TARGET_FILE:somnium_fixture_missing_symbol>"
                --output "${CMAKE_BINARY_DIR}/bin/fixture-modules/missing_symbol.json"
            DEPENDS somnium_fixture_missing_symbol VERBATIM)
        add_executable(somnium_module_fixture_tests tests/module_reload.cpp)
        target_link_libraries(somnium_module_fixture_tests PRIVATE somnium::runtime somnium::platform)
        somnium_configure_target(somnium_module_fixture_tests)
        add_dependencies(somnium_module_fixture_tests ${fixture_publications}
            somnium_fixture_missing_symbol_publication)
        add_test(NAME somnium_module_fixture_tests COMMAND somnium_module_fixture_tests
            "${CMAKE_BINARY_DIR}/bin/fixture-modules" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/module"
            "${CMAKE_BINARY_DIR}/module-fixture-proof.json")
        set_tests_properties(somnium_module_fixture_tests PROPERTIES TIMEOUT 120)
        add_test(NAME somnium_audio_fixture_lifecycle COMMAND somnium_audio_lifecycle
            "${CMAKE_BINARY_DIR}/bin/fixture-modules" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/module"
            "${CMAKE_BINARY_DIR}/audio-fixture-lifecycle.json" scene.json input.json)
        set_tests_properties(somnium_audio_fixture_lifecycle PROPERTIES TIMEOUT 240 ENVIRONMENT "SDL_AUDIO_DRIVER=dummy")
        add_executable(somnium_shader_reload_offscreen tests/shader_reload_offscreen.cpp)
        target_include_directories(somnium_shader_reload_offscreen PRIVATE src)
        target_link_libraries(somnium_shader_reload_offscreen PRIVATE somnium::runtime somnium::renderer somnium::platform SDL3::SDL3 nlohmann_json::nlohmann_json)
        target_compile_definitions(somnium_shader_reload_offscreen PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
        somnium_configure_target(somnium_shader_reload_offscreen)
    endif()
    somnium_add_test(somnium_runtime_tests tests/fixed_step_tests.cpp runtime)
    somnium_add_test(somnium_scene_extraction_tests tests/scene_extraction_tests.cpp runtime)
    target_include_directories(somnium_scene_extraction_tests PRIVATE src)
    target_link_libraries(somnium_scene_extraction_tests PRIVATE somnium::renderer)
    add_executable(somnium_renderer_offscreen tests/cube.cpp)
    target_include_directories(somnium_renderer_offscreen PRIVATE src)
    target_link_libraries(somnium_renderer_offscreen PRIVATE somnium::runtime somnium::assets
        somnium::renderer somnium::platform SDL3::SDL3 nlohmann_json::nlohmann_json)
    target_compile_definitions(somnium_renderer_offscreen PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
    somnium_configure_target(somnium_renderer_offscreen)
    add_test(NAME somnium_cube_reference_tests COMMAND "${Python3_EXECUTABLE}"
        "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/gpu/cube_reference.py" --verify)
    add_executable(somnium_scene_offscreen tests/scene.cpp)
    target_include_directories(somnium_scene_offscreen PRIVATE src)
    target_link_libraries(somnium_scene_offscreen PRIVATE somnium::runtime somnium::renderer
        somnium::platform SDL3::SDL3)
    target_compile_definitions(somnium_scene_offscreen PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
    somnium_configure_target(somnium_scene_offscreen)
    add_test(NAME somnium_scene_reference_tests COMMAND "${Python3_EXECUTABLE}"
        "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/gpu/scene_reference.py" --verify)
endif()
