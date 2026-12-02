# Generates native glyph atlases offline, separate from the engine's compile graph.
# Every source dependency is explicit; install contains products and licence only.
function(somnium_add_font)
    cmake_parse_arguments(FONT "" "NAME;SOURCE;TOOL_SOURCE" "" ${ARGN})
    if(NOT FONT_TOOL_SOURCE)
        set(FONT_TOOL_SOURCE "${SOMNIUM_ENGINE_SOURCE_DIR}/tools/fonts")
    endif()
    set(output "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets/fonts/${FONT_NAME}")
    set(products "${output}/font.json" "${output}/OFL.txt")
    foreach(scale RANGE 1 4)
        list(APPEND products "${output}/atlas-${scale}.r8")
    endforeach()
    add_custom_command(OUTPUT ${products}
        COMMAND "${Python3_EXECUTABLE}" "${FONT_TOOL_SOURCE}/build.py"
            --source "${FONT_SOURCE}" --tool-source "${FONT_TOOL_SOURCE}"
            --build "${CMAKE_BINARY_DIR}/offline/font-baker"
            --output "${output}" --cmake "${CMAKE_COMMAND}" --ninja "${CMAKE_MAKE_PROGRAM}"
            --compiler "${CMAKE_CXX_COMPILER}" --stb "${stb_SOURCE_DIR}" --json "${json_SOURCE_DIR}/include"
        DEPENDS "${FONT_TOOL_SOURCE}/build.py" "${FONT_TOOL_SOURCE}/bake.cpp"
            "${FONT_TOOL_SOURCE}/../host/utf8.manifest"
            "${FONT_TOOL_SOURCE}/CMakeLists.txt" "${FONT_SOURCE}/NotoSans-Regular.ttf"
            "${FONT_SOURCE}/charset.json" "${FONT_SOURCE}/provenance.json" "${FONT_SOURCE}/OFL.txt"
            "${stb_SOURCE_DIR}/stb_truetype.h"
        COMMENT "Offline native font atlases: ${FONT_NAME} (1x through 4x)" VERBATIM)
    add_custom_target(somnium_font_${FONT_NAME} ALL DEPENDS ${products})
    install(FILES ${products} DESTINATION "bin/assets/fonts/${FONT_NAME}")
endfunction()
