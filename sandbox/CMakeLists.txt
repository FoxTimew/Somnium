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
if(SOMNIUM_DATA_MODE STREQUAL "DEVELOPMENT")
    target_compile_definitions(sandbox PRIVATE SOMNIUM_DEVELOPMENT_ASSETS="${PROJECT_SOURCE_DIR}/assets")
endif()
add_dependencies(sandbox somnium_font_noto)
install(TARGETS sandbox RUNTIME DESTINATION bin)
if(SOMNIUM_DATA_MODE STREQUAL "COOKED")
    # An explicit level manifest populates shipping's only root; development still reads sources.
    # This is byte-for-byte staging, not cooking, conversion or a distribution package.
    set(playable_manifest "${PROJECT_SOURCE_DIR}/assets/playable_manifest.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${playable_manifest}")
    file(READ "${playable_manifest}" playable_json)
    string(JSON playable_count LENGTH "${playable_json}" files)
    math(EXPR playable_last "${playable_count} - 1")
    set(playable_outputs)
    foreach(index RANGE ${playable_last})
        string(JSON path GET "${playable_json}" files ${index})
        if(IS_ABSOLUTE "${path}" OR path MATCHES "(^|/)\\.\\.(/|$)")
            message(FATAL_ERROR "Playable manifest escapes asset root: ${path}")
        endif()
        set(source "${PROJECT_SOURCE_DIR}/assets/${path}")
        set(output "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets/${path}")
        get_filename_component(directory "${output}" DIRECTORY)
        get_filename_component(relative_directory "${path}" DIRECTORY)
        add_custom_command(OUTPUT "${output}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${directory}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${source}" "${output}"
            DEPENDS "${source}" VERBATIM)
        list(APPEND playable_outputs "${output}")
        install(FILES "${source}" DESTINATION "bin/assets/${relative_directory}")
    endforeach()
    add_custom_target(somnium_playable_data DEPENDS ${playable_outputs})
    add_dependencies(sandbox somnium_playable_data)
endif()
if(BUILD_TESTING)
    add_executable(somnium_game_ui_proof "${PROJECT_SOURCE_DIR}/tools/host/composition_scenario.cpp"
        "${PROJECT_SOURCE_DIR}/game/src/project_entry.cpp"
        "${PROJECT_SOURCE_DIR}/tools/testing/allocation_probe.cpp")
    target_include_directories(somnium_game_ui_proof PRIVATE
        "${PROJECT_SOURCE_DIR}/tools/testing"
        "${PROJECT_SOURCE_DIR}/engine/runtime/src")
    target_link_libraries(somnium_game_ui_proof PRIVATE somnium::game somnium::renderer somnium::platform)
    target_compile_definitions(somnium_game_ui_proof PRIVATE SOMNIUM_GPU_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
    somnium_configure_target(somnium_game_ui_proof)
    if(MSVC)
        target_sources(somnium_game_ui_proof PRIVATE "${PROJECT_SOURCE_DIR}/tools/host/utf8.manifest")
    endif()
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
