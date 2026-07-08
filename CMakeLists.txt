cmake_minimum_required(VERSION 3.16)

project(morph_apps CXX C)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(SenselApi)

add_subdirectory(morph-cataret)
add_subdirectory(morph-cauldron)
add_subdirectory(morph-hydra)
add_subdirectory(morph-knot)
add_subdirectory(morph-lyra)
add_subdirectory(morph-sketch)
add_subdirectory(morph-strange)
