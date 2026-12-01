# Configures the sandbox consumer and its actual sources.
# No empty executable or dummy implementation is introduced.
add_executable(sandbox src/main.cpp)
target_link_libraries(sandbox PRIVATE somnium::runtime)
if(SOMNIUM_ENABLE_ITERATION)
    add_dependencies(sandbox somnium_game_module_publication)
else()
    target_link_libraries(sandbox PRIVATE somnium_game)
endif()
somnium_configure_target(sandbox)
install(TARGETS sandbox RUNTIME DESTINATION bin)
if(BUILD_TESTING)
    add_executable(somnium_game_ui_proof tests/game_ui.cpp
        "${PROJECT_SOURCE_DIR}/tools/testing/allocation_probe.cpp")
    target_include_directories(somnium_game_ui_proof PRIVATE
        "${PROJECT_SOURCE_DIR}/tools/testing" "${PROJECT_SOURCE_DIR}/game/tests"
        "${PROJECT_SOURCE_DIR}/engine/runtime/src")
    target_link_libraries(somnium_game_ui_proof PRIVATE somnium::game somnium::renderer somnium::platform)
    target_compile_definitions(somnium_game_ui_proof PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
    somnium_configure_target(somnium_game_ui_proof)
    add_dependencies(somnium_game_ui_proof somnium_font_noto)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(game_ui_allocation_map "${PROJECT_SOURCE_DIR}/tools/testing/allocation_probe.map")
        target_link_options(somnium_game_ui_proof PRIVATE "LINKER:--version-script=${game_ui_allocation_map}")
        set_property(TARGET somnium_game_ui_proof APPEND PROPERTY LINK_DEPENDS "${game_ui_allocation_map}")
    endif()
    add_test(NAME somnium_audio_options COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tools/test_audio_options.py" $<TARGET_FILE:sandbox>)
    if(SOMNIUM_DATA_MODE STREQUAL "COOKED")
        add_test(NAME somnium_window_smoke COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tools/test_package.py" --executable $<TARGET_FILE:sandbox>
            --scene "${PROJECT_SOURCE_DIR}/assets/scenes/courtyard.json"
            --input "${PROJECT_SOURCE_DIR}/assets/input/courtyard.json")
    else()
        add_test(NAME somnium_window_smoke COMMAND sandbox --mute --gain 0.25 --frames 12)
    endif()
    set_tests_properties(somnium_window_smoke PROPERTIES TIMEOUT 30 LABELS "window"
        ENVIRONMENT "SDL_ASSERT=abort;SDL_LOGGING=*=verbose;SDL_AUDIO_DRIVER=dummy")
    if(SOMNIUM_ENABLE_ITERATION)
        add_test(NAME somnium_iteration_window_smoke COMMAND sandbox --mode edit --frames 12)
        set_tests_properties(somnium_iteration_window_smoke PROPERTIES TIMEOUT 30 LABELS "window"
            ENVIRONMENT "SDL_ASSERT=abort;SDL_LOGGING=*=verbose;SDL_AUDIO_DRIVER=dummy")
    endif()
endif()
