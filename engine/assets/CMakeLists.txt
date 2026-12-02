# Imports immutable CPU data through injected readers, with private pinned decoders.
# The module has no platform or GPU dependency.
add_library(somnium_assets STATIC src/image_loader.cpp src/model.cpp src/model_loader.cpp src/animation_import.cpp src/sound_loader.cpp
    src/font.cpp src/font_loader.cpp)
add_library(somnium::assets ALIAS somnium_assets)
target_include_directories(somnium_assets PUBLIC include)
target_link_libraries(somnium_assets PUBLIC somnium::core PRIVATE somnium_cgltf somnium_stb nlohmann_json::nlohmann_json)
somnium_configure_target(somnium_assets)
if(BUILD_TESTING)
    somnium_add_test(somnium_assets_tests tests/asset_tests.cpp assets)
    target_sources(somnium_assets_tests PRIVATE tests/animation_import_tests.cpp tests/third_party_import_tests.cpp tests/sound_tests.cpp tests/font_tests.cpp)
    add_dependencies(somnium_assets_tests somnium_font_noto)
    target_compile_definitions(somnium_assets_tests PRIVATE SOMNIUM_FONT_PRODUCTS="${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets/fonts/noto")
    target_link_libraries(somnium_assets_tests PRIVATE nlohmann_json::nlohmann_json)
    target_compile_definitions(somnium_assets_tests PRIVATE SOMNIUM_ASSET_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    target_compile_definitions(somnium_assets_tests PRIVATE SOMNIUM_CHARACTER="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/original/character.glb")
    add_test(NAME somnium_assets_warning COMMAND "${Python3_EXECUTABLE}"
        "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/assets/test_warning.py" $<TARGET_FILE:somnium_assets_tests>)
    add_test(NAME somnium_sound_fixture_sources COMMAND "${Python3_EXECUTABLE}"
        "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/assets/generate_wav_fixtures.py" --verify)
endif()
