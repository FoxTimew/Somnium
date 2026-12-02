# Assembles only declared shader roles, font products and static-player source assets.
# Defaults and overrides have separate intermediates; a project publication has one writer.
function(somnium_project_resources host)
    set(products "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets")
    foreach(index IN LISTS P_FONTS)
        set(font_id "${P_FONT_${index}_ID}")
        set(font "${P_FONT_${index}_SOURCE}")
        set(charset "${P_FONT_${index}_CHARSET}")
        set(license "${P_FONT_${index}_LICENSE}")
        get_filename_component(license_name "${license}" NAME)
        set(output "${products}/fonts/${font_id}")
        set(files "${output}/font.json" "${output}/${license_name}")
        foreach(scale RANGE 1 4)
            list(APPEND files "${output}/atlas-${scale}.r8")
        endforeach()
        add_custom_command(OUTPUT ${files}
            COMMAND "${Python3_EXECUTABLE}" "${engine}/tools/fonts/build.py"
                --font "${font}" --charset "${charset}" --license "${license}"
                --tool-source "${engine}/tools/fonts"
                --build "${CMAKE_BINARY_DIR}/offline/${P_ID}-${font_id}-baker"
                --output "${output}" --cmake "${CMAKE_COMMAND}" --ninja "${CMAKE_MAKE_PROGRAM}"
                --compiler "${CMAKE_CXX_COMPILER}" --stb "${stb_SOURCE_DIR}" --json "${json_SOURCE_DIR}/include"
            DEPENDS "${font}" "${charset}" "${license}" "${engine}/tools/fonts/build.py"
                "${engine}/tools/fonts/bake.cpp" "${engine}/tools/fonts/CMakeLists.txt"
                "${engine}/tools/host/utf8.manifest" "${stb_SOURCE_DIR}/stb_truetype.h"
            COMMENT "Offline project font ${font_id}" VERBATIM)
        add_custom_target(${P_ID}_font_${font_id} DEPENDS ${files})
        add_dependencies(${host} ${P_ID}_font_${font_id})
    endforeach()

    set(resources "${P_ID}_shaders")
    add_custom_target(${resources})
    add_dependencies(${resources} somnium_renderer)
    set(roles model.vertex model.lambert model.ambient model.skinned ui.vertex ui.fragment)
    set(names modelVertex modelFragment modelAmbient modelSkinned uiVertex uiFragment)
    set(model_stages)
    set(ui_stages)
    foreach(index RANGE 0 5)
        list(GET roles ${index} role)
        list(GET names ${index} default_name)
        set(selected "${default_name}")
        foreach(field MANIFEST DEPFILE SOURCE INCLUDES)
            get_target_property(default_${field} somnium_renderer "SOMNIUM_SHADER_${default_name}_${field}")
            set_property(TARGET ${resources} PROPERTY "SOMNIUM_SHADER_${selected}_${field}" "${default_${field}}")
        endforeach()
        foreach(override IN LISTS P_SHADERS)
            if(NOT P_SHADER_${override}_ROLE STREQUAL role)
                continue()
            endif()
            string(REPLACE "-" "_" prefix "${P_ID}")
            set(selected "${prefix}_${default_name}")
            if(role MATCHES "\\.(vertex|skinned)$")
                set(stage vertex)
                set(entry vsMain)
            else()
                set(stage fragment)
                set(entry psMain)
            endif()
            set(shader_options)
            get_filename_component(source_directory "${P_SHADER_${override}_SOURCE}" DIRECTORY)
            if(role STREQUAL "model.skinned")
                get_directory_property(joints DIRECTORY "${engine}/engine/renderer" DEFINITION somnium_skin_joints)
                get_directory_property(epsilon DIRECTORY "${engine}/engine/renderer" DEFINITION somnium_skin_epsilon)
                list(APPEND shader_options DEFINES "SOMNIUM_SKIN_JOINTS=${joints}"
                    "SOMNIUM_SKIN_NORMAL_EPSILON=${epsilon}"
                    DEPENDENCIES "${engine}/engine/core/include/somnium/core/conventions.hpp")
            endif()
            somnium_add_shaders(TARGET ${resources} NAME ${selected}
                SOURCE "${P_SHADER_${override}_SOURCE}" STAGE ${stage} ENTRYPOINT ${entry}
                INCLUDE_DIRECTORY "${engine}/engine/renderer/shaders"
                INCLUDE_DIRECTORIES "${source_directory}" ${P_SHADER_${override}_INCLUDES}
                ${shader_options})
            get_target_property(candidate ${resources} "SOMNIUM_SHADER_${selected}_MANIFEST")
            string(REGEX REPLACE "\\.json$" ".layout.json" baseline_layout "${default_MANIFEST}")
            string(REGEX REPLACE "\\.json$" ".layout.json" candidate_layout "${candidate}")
            add_custom_target(${selected}_layout_check
                COMMAND "${Python3_EXECUTABLE}" "${engine}/tools/projects/check_shader_layout.py"
                    --baseline "${baseline_layout}" --candidate "${candidate_layout}" --role "${role}"
                DEPENDS "${baseline_layout}" "${candidate_layout}" VERBATIM)
        endforeach()
        string(REPLACE "." ";" split_role "${role}")
        list(GET split_role 0 program)
        list(GET split_role 1 stage_role)
        list(APPEND ${program}_stages "${stage_role}=${selected}")
        # Static renderer entry points retain their established logical manifest names.
        # The manifest itself identifies the explicit selected stage artifacts.
        get_target_property(manifest ${resources} "SOMNIUM_SHADER_${selected}_MANIFEST")
        get_filename_component(default_file "${default_MANIFEST}" NAME)
        add_custom_target(${P_ID}_${default_name}_products
            COMMAND "${Python3_EXECUTABLE}" "${engine}/tools/projects/copy_shader.py"
                "${manifest}" --output "${products}/shaders" --manifest-name "${default_file}"
            DEPENDS "${manifest}" VERBATIM)
        add_dependencies(${resources} ${P_ID}_${default_name}_products)
        if(TARGET ${selected}_layout_check)
            add_dependencies(${P_ID}_${default_name}_products ${selected}_layout_check)
        endif()
    endforeach()
    if(SOMNIUM_ENABLE_ITERATION)
        foreach(program model ui)
            somnium_add_shader_program(TARGET ${resources} NAME ${program} STAGES ${${program}_stages})
            foreach(override IN LISTS P_SHADERS)
                if(P_SHADER_${override}_ROLE MATCHES "^${program}\\.")
                    list(FIND roles "${P_SHADER_${override}_ROLE}" index)
                    list(GET names ${index} default_name)
                    add_dependencies(${resources}_${program}_program ${prefix}_${default_name}_layout_check)
                endif()
            endforeach()
        endforeach()
    endif()
    add_dependencies(${host} ${resources})
    if(SOMNIUM_DATA_MODE STREQUAL "COOKED")
        set(outputs)
        foreach(path IN LISTS P_EXPORT_ASSETS)
            get_filename_component(parent "${products}/${path}" DIRECTORY)
            add_custom_command(OUTPUT "${products}/${path}"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${parent}"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${P_ASSETS_ROOT}/${path}" "${products}/${path}"
                DEPENDS "${P_ASSETS_ROOT}/${path}" VERBATIM)
            list(APPEND outputs "${products}/${path}")
        endforeach()
        add_custom_target(${P_ID}_player_assets DEPENDS ${outputs})
        add_dependencies(${host} ${P_ID}_player_assets)
    endif()
endfunction()
