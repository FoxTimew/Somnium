# Creates a real install export from existing targets without editing their files.
# Header buckets preserve each target's direct include search order after relocation.
find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
file(TO_CMAKE_PATH "${Python3_EXECUTABLE}" spike_python)
function(spike_collect directory)
    get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS targets)
        get_target_property(kind ${target} TYPE)
        # SDL collectors hold build metadata and private source lists; no library
        # links them. They are not consumer interfaces to install.
        if(kind MATCHES "^(STATIC|SHARED|INTERFACE)_LIBRARY$" AND
                NOT target MATCHES "^somnium_game($|_)" AND
                NOT target MATCHES "^SDL3(_test)?-collector$" AND
                NOT target STREQUAL "spike_game_api")
            set_property(GLOBAL APPEND PROPERTY SPIKE_EXPORT_TARGETS "${target}")
        endif()
    endforeach()
    get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(child IN LISTS children)
        spike_collect("${child}")
    endforeach()
endfunction()
spike_collect("${SPIKE_ENGINE}")
get_property(exported GLOBAL PROPERTY SPIKE_EXPORT_TARGETS)
list(REMOVE_DUPLICATES exported)
set(header_lists "${CMAKE_BINARY_DIR}/spike-headers")
file(MAKE_DIRECTORY "${header_lists}")
foreach(target IN LISTS exported)
    set_target_properties(${target} PROPERTIES EXPORT_NAME "${target}" INSTALL_RPATH "$ORIGIN")
    get_target_property(roots ${target} INTERFACE_INCLUDE_DIRECTORIES)
    if(NOT roots)
        set(roots "")
    endif()
    file(GENERATE OUTPUT "${header_lists}/${target}.txt"
        CONTENT "$<JOIN:$<TARGET_GENEX_EVAL:${target},${roots}>,\n>\n" TARGET ${target})
    foreach(property INTERFACE_INCLUDE_DIRECTORIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES)
        get_target_property(original ${target} ${property})
        set(scoped)
        if(original)
            foreach(root IN LISTS original)
                list(APPEND scoped "$<BUILD_INTERFACE:${root}>")
            endforeach()
        endif()
        list(APPEND scoped "$<INSTALL_INTERFACE:include/${target}>")
        set_property(TARGET ${target} PROPERTY ${property} "${scoped}")
    endforeach()
endforeach()
install(TARGETS ${exported} EXPORT SpikeEngine
    RUNTIME DESTINATION bin COMPONENT project-spike
    LIBRARY DESTINATION lib COMPONENT project-spike
    ARCHIVE DESTINATION lib COMPONENT project-spike)
install(EXPORT SpikeEngine FILE EngineTargets.cmake NAMESPACE SomniumInternal::
    DESTINATION lib/cmake/Somnium COMPONENT project-spike)
if(MSVC)
    # JSON's public interface references its installed debugger visualizer.
    get_target_property(json_source nlohmann_json SOURCE_DIR)
    install(FILES "${json_source}/nlohmann_json.natvis"
        DESTINATION . COMPONENT project-spike)
endif()
set(SPIKE_EXPECTED_COMPILER "${CMAKE_CXX_COMPILER_ID}-${CMAKE_CXX_COMPILER_VERSION}")
set(SPIKE_EXPECTED_BUILD_TYPE "${CMAKE_BUILD_TYPE}")
set(SPIKE_EXPECTED_CRT "${CMAKE_MSVC_RUNTIME_LIBRARY}")
configure_file("${CMAKE_CURRENT_LIST_DIR}/InstalledConfig.cmake.in"
    "${CMAKE_BINARY_DIR}/SomniumConfig.cmake" @ONLY)
install(FILES "${CMAKE_BINARY_DIR}/SomniumConfig.cmake"
    "${CMAKE_CURRENT_LIST_DIR}/../provider/Project.cmake"
    "${CMAKE_CURRENT_LIST_DIR}/../provider/host.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../provider/module.cpp"
    "${SPIKE_ENGINE}/tools/gameplay/publish.py"
    DESTINATION lib/cmake/Somnium COMPONENT project-spike)
install(CODE "execute_process(COMMAND \"${spike_python}\"
    \"${CMAKE_CURRENT_LIST_DIR}/install_headers.py\" \"${header_lists}\"
    \"\${CMAKE_INSTALL_PREFIX}/include\" COMMAND_ERROR_IS_FATAL ANY)"
    COMPONENT project-spike)
add_custom_target(spike_sdk DEPENDS ${exported})
