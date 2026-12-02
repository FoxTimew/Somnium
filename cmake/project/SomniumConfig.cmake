# Exposes the source provider through the documented package interface.
# No project file records this location; the CLI/IDE supplies Somnium_DIR locally.
include_guard(GLOBAL)
get_filename_component(SOMNIUM_ENGINE_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
option(SOMNIUM_PROJECT_TESTING "Build project CPU tests through its public API" ON)
if(SOMNIUM_PROJECT_TESTING)
    # CTest's directory marker must outlive somnium_add_project's function scope.
    enable_testing()
endif()
include("${CMAKE_CURRENT_LIST_DIR}/Project.cmake")
set(Somnium_FOUND TRUE)
