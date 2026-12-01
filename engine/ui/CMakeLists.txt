# Builds immediate game UI independently of the renderer and all debug tools.
# Its only output is the neutral core quad list; state is supplied by gameplay.
add_library(somnium_ui STATIC src/layout.cpp src/context.cpp src/interaction.cpp)
add_library(somnium::ui ALIAS somnium_ui)
target_include_directories(somnium_ui PUBLIC include)
target_link_libraries(somnium_ui PUBLIC somnium::core somnium::input somnium::assets)
somnium_configure_target(somnium_ui)
if(BUILD_TESTING)
    somnium_add_test(somnium_ui_tests tests/ui_tests.cpp ui)
    add_dependencies(somnium_ui_tests somnium_font_noto)
    target_compile_definitions(somnium_ui_tests PRIVATE
        SOMNIUM_FONT_PRODUCTS="${CMAKE_BINARY_DIR}/bin/assets/fonts/noto")
endif()
