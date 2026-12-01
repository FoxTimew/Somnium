# Supplies one consumer interface for both temporary engine providers.
# This prototype is intentionally removed when the production interface replaces it.
find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
cmake_file_api(QUERY API_VERSION 1 CODEMODEL 2)
if(MSVC)
    string(REGEX REPLACE "(^| )[/-]EHsc( |$)" " " CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
endif()

function(somnium_add_project)
    cmake_parse_arguments(P "" "NAME" "SOURCES" ${ARGN})
    if(P_UNPARSED_ARGUMENTS OR NOT P_NAME OR NOT P_SOURCES)
        message(FATAL_ERROR "somnium_add_project requires NAME and SOURCES")
    endif()
    set(adapter "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    if(SOMNIUM_ENABLE_ITERATION)
        add_library(${P_NAME}_game MODULE ${P_SOURCES} "${adapter}/module.cpp")
        set_target_properties(${P_NAME}_game PROPERTIES
            CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES
            WINDOWS_EXPORT_ALL_SYMBOLS OFF)
    else()
        add_library(${P_NAME}_game STATIC ${P_SOURCES})
    endif()
    target_link_libraries(${P_NAME}_game PRIVATE somnium::game_api)
    add_executable(${P_NAME}_proof "${adapter}/host.cpp")
    target_link_libraries(${P_NAME}_proof PRIVATE somnium::game_api)
    if(SOMNIUM_ENABLE_ITERATION)
        add_dependencies(${P_NAME}_proof ${P_NAME}_game)
        add_custom_command(TARGET ${P_NAME}_game POST_BUILD
            COMMAND "${Python3_EXECUTABLE}" "${SPIKE_PUBLISH_SCRIPT}"
                --binary "$<TARGET_FILE:${P_NAME}_game>"
                --output "${CMAKE_BINARY_DIR}/publication/game.json" VERBATIM)
        if(WIN32)
            add_custom_command(TARGET ${P_NAME}_proof POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "$<TARGET_FILE:${SPIKE_SHARED_TARGET}>" "$<TARGET_FILE:${SPIKE_SDL_TARGET}>"
                    "$<TARGET_FILE_DIR:${P_NAME}_proof>" VERBATIM)
        endif()
    else()
        target_link_libraries(${P_NAME}_proof PRIVATE ${P_NAME}_game)
    endif()
    foreach(target ${P_NAME}_game ${P_NAME}_proof)
        set_target_properties(${target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /WX /GR- /EHs-c- /utf-8)
            target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror
                -fno-exceptions -fno-rtti)
        endif()
    endforeach()
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/spike-artifacts.json" CONTENT
        "{\"host\":\"$<TARGET_FILE:${P_NAME}_proof>\",\"game\":\"$<TARGET_FILE:${P_NAME}_game>\"}\n")
endfunction()
