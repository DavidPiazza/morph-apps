if(TARGET sensel::morph)
    set(SENSEL_MORPH_TARGET sensel::morph)
    return()
elseif(TARGET sensel_morph)
    set(SENSEL_MORPH_TARGET sensel_morph)
    return()
endif()

set(SENSEL_API_DIR "" CACHE PATH "Path to a local sensel-api checkout")

if(NOT SENSEL_API_DIR AND DEFINED ENV{SENSEL_API_DIR})
    set(SENSEL_API_DIR "$ENV{SENSEL_API_DIR}" CACHE PATH "Path to a local sensel-api checkout" FORCE)
endif()

if(NOT SENSEL_API_DIR)
    foreach(candidate
            "${CMAKE_CURRENT_LIST_DIR}/../../sensel-api-cpp"
            "${CMAKE_CURRENT_LIST_DIR}/../../sensel-api")
        if(EXISTS "${candidate}/CMakeLists.txt")
            get_filename_component(candidate_real "${candidate}" REALPATH)
            set(SENSEL_API_DIR "${candidate_real}" CACHE PATH "Path to a local sensel-api checkout" FORCE)
            break()
        endif()
    endforeach()
endif()

if(SENSEL_API_DIR AND EXISTS "${SENSEL_API_DIR}/CMakeLists.txt")
    add_subdirectory("${SENSEL_API_DIR}" "${CMAKE_BINARY_DIR}/sensel-api")
else()
    include(FetchContent)
    set(SENSEL_API_GIT_REPOSITORY "https://github.com/DavidPiazza/sensel-api.git"
        CACHE STRING "Git repository for sensel-api")
    set(SENSEL_API_GIT_TAG "cpp-bindings"
        CACHE STRING "Git ref for sensel-api")
    FetchContent_Declare(sensel_api
        GIT_REPOSITORY "${SENSEL_API_GIT_REPOSITORY}"
        GIT_TAG "${SENSEL_API_GIT_TAG}")
    FetchContent_MakeAvailable(sensel_api)
endif()

if(TARGET sensel::morph)
    set(SENSEL_MORPH_TARGET sensel::morph)
elseif(TARGET sensel_morph)
    set(SENSEL_MORPH_TARGET sensel_morph)
else()
    message(FATAL_ERROR "sensel-api did not provide a sensel_morph target")
endif()
