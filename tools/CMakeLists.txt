# Configures the tools consumer and its actual sources.
# No empty executable or dummy implementation is introduced.
if(SOMNIUM_VERIFY_SHADERCROSS_LIBRARY)
    add_library(somnium_shadercross STATIC "${shadercross_SOURCE_DIR}/src/SDL_shadercross.c")
    target_include_directories(somnium_shadercross SYSTEM PUBLIC "${shadercross_SOURCE_DIR}/include")
    target_compile_definitions(somnium_shadercross PRIVATE SDL_SHADERCROSS_DXC)
    target_link_libraries(somnium_shadercross PRIVATE SDL3::SDL3 spirv-cross-c)
endif()
# Phase 0 compiles the full library; the DXC-linked offline CLI is a phase 1 tool.
# No HLSL compiler is linked into any engine module or sandbox.
if(BUILD_TESTING)
    add_test(NAME somnium_project_contract_tests COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/projects/test_contract.py")
    foreach(project_test api commands configure)
        add_test(NAME somnium_project_${project_test}_tests COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/projects/test_${project_test}.py")
    endforeach()
    add_executable(somnium_host_description_tests host/project_description_tests.cpp host/project_description.cpp)
    target_compile_definitions(somnium_host_description_tests PRIVATE SOMNIUM_PROJECT_CONTRACT_VERSION=1)
    if(SOMNIUM_DATA_MODE STREQUAL "DEVELOPMENT")
        target_compile_definitions(somnium_host_description_tests PRIVATE SOMNIUM_PROJECT_DEVELOPMENT=1)
    endif()
    target_link_libraries(somnium_host_description_tests PRIVATE somnium::scene somnium::platform doctest::doctest_with_main)
    somnium_configure_target(somnium_host_description_tests)
    add_test(NAME somnium_host_description_tests COMMAND somnium_host_description_tests)
    add_test(NAME somnium_font_products COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/fonts/verify.py"
        --products "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets/fonts/noto"
        --expected "${SOMNIUM_ENGINE_SOURCE_DIR}/engine/runtime/tests/fixtures/fonts/noto/products.json")
    add_test(NAME somnium_font_build_tests COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/fonts/test_build.py"
        --root "${SOMNIUM_ENGINE_SOURCE_DIR}" --work "${CMAKE_CURRENT_BINARY_DIR}/font-build-tests"
        --cmake "${CMAKE_COMMAND}" --ninja "${CMAKE_MAKE_PROGRAM}" --compiler "${CMAKE_CXX_COMPILER}"
        --stb "${stb_SOURCE_DIR}" --json "${json_SOURCE_DIR}")
    set_tests_properties(somnium_font_build_tests PROPERTIES TIMEOUT 120 LABELS "fonts")
    add_test(NAME somnium_game_module_guard_rules COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_game_module.py")
    add_test(NAME somnium_game_publication_tests COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/gameplay/test_publish.py")
    add_test(NAME somnium_shader_reload_tool_tests
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/test_reload.py")
    add_test(NAME somnium_shader_reload_reference_tests
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/reload_reference.py" --verify)
    add_test(NAME somnium_shader_build_tests
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/test_build.py"
            --root "${SOMNIUM_ENGINE_SOURCE_DIR}" --work "${CMAKE_CURRENT_BINARY_DIR}/shader-build-tests"
            --compiler "${SOMNIUM_SHADERCROSS_EXECUTABLE}"
            --cmake "${CMAKE_COMMAND}" --ninja "${CMAKE_MAKE_PROGRAM}")
    set_tests_properties(somnium_shader_build_tests PROPERTIES TIMEOUT 120 LABELS "shaders")
    add_executable(somnium_dependency_tests dependencies/dependency_tests.cpp)
    target_link_libraries(somnium_dependency_tests PRIVATE somnium::core EnTT::EnTT
        nlohmann_json::nlohmann_json somnium_cgltf somnium_stb doctest::doctest_with_main)
    somnium_configure_target(somnium_dependency_tests)
    add_test(NAME somnium_dependency_tests COMMAND somnium_dependency_tests)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME somnium_architecture
        COMMAND "${Python3_EXECUTABLE}" "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/check_architecture.py"
        "${SOMNIUM_ENGINE_SOURCE_DIR}")
    add_test(NAME somnium_architecture_rules
        COMMAND "${Python3_EXECUTABLE}" "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/test_architecture.py")
endif()
