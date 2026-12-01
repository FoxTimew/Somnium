# Identical external consumer for source and relocated installed providers.
# No repository path or provider-specific target appears in project code.
cmake_minimum_required(VERSION 3.28)
project(ExternalCounter LANGUAGES C CXX)
find_package(Somnium CONFIG REQUIRED)
somnium_add_project(NAME counter SOURCES game.cpp)
