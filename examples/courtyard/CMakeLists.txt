# A project consumes only the documented facade, supplied by local user presets.
# No engine path or implementation target belongs in this versioned file.
cmake_minimum_required(VERSION 3.28)
project(SomniumProject LANGUAGES C CXX)
find_package(Somnium CONFIG REQUIRED)
somnium_add_project(MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/project.json")
