cmake_minimum_required(VERSION 3.16)
project(morph_cauldron CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/../cmake")
include(SenselApi)

# --- miniaudio, fetched at configure time (header-only) ---
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
FetchContent_Declare(miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.21)
FetchContent_GetProperties(miniaudio)
if(NOT miniaudio_POPULATED)
    FetchContent_Populate(miniaudio)
endif()

set(COMMON ${CMAKE_CURRENT_SOURCE_DIR}/../common)

add_executable(morph-cauldron
    src/main.cpp
    src/cauldron.cpp
    ${COMMON}/miniaudio_impl.cpp)

target_include_directories(morph-cauldron PRIVATE ${miniaudio_SOURCE_DIR} ${COMMON})
target_link_libraries(morph-cauldron PRIVATE ${SENSEL_MORPH_TARGET})

if(APPLE)
    target_link_libraries(morph-cauldron PRIVATE
        "-framework CoreAudio" "-framework AudioToolbox" "-framework AudioUnit"
        "-framework CoreFoundation")
else()
    find_package(Threads REQUIRED)
    target_link_libraries(morph-cauldron PRIVATE Threads::Threads ${CMAKE_DL_LIBS} m)
endif()
