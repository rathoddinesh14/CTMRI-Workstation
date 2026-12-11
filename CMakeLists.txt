cmake_minimum_required(VERSION 3.25)

project(CTMRIWorkstation
    VERSION 0.1.0
    LANGUAGES C CXX
)

# --------------------------------------------------
# Global C++ configuration
# --------------------------------------------------

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
include(CTest)

# --------------------------------------------------
# Build options
# --------------------------------------------------

option(CTMRI_BUILD_APP "Build the CTMRI workstation application" ON)
option(CTMRI_BUILD_TESTS "Build CTMRI tests" ${BUILD_TESTING})

# --------------------------------------------------
# Common compiler configuration
# --------------------------------------------------

function(ctmri_configure_target target)
    target_compile_features(${target} PUBLIC cxx_std_20)

    set_target_properties(${target} PROPERTIES
        CXX_EXTENSIONS OFF
    )

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
        )
    endif()
endfunction()

# --------------------------------------------------
# External dependencies
# --------------------------------------------------

set(VISHWAKARMA_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(VISHWAKARMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    vishwakarma
    GIT_REPOSITORY https://github.com/rathoddinesh14/vishwakarma.git
    GIT_TAG 138ead3f01ad3c8da95a3d02fe380357440e4606
    GIT_SHALLOW FALSE
)

FetchContent_MakeAvailable(vishwakarma)

find_package(DCMTK REQUIRED)

if(NOT TARGET DCMTK::DCMTK)
    add_library(DCMTK::DCMTK INTERFACE IMPORTED)

    set_target_properties(DCMTK::DCMTK PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${DCMTK_INCLUDE_DIRS}"
        INTERFACE_LINK_LIBRARIES "${DCMTK_LIBRARIES}"
    )
endif()

# --------------------------------------------------
# DICOM module
# --------------------------------------------------

# Automatically discover DICOM implementation files.
file(GLOB_RECURSE CTMRI_DICOM_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/dicom/*.cpp"
)

if(CTMRI_DICOM_SOURCES)
    add_library(ctmri-dicom
        ${CTMRI_DICOM_SOURCES}
    )

    target_include_directories(ctmri-dicom
        PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}/include"
    )

    target_link_libraries(ctmri-dicom
        PUBLIC
            DCMTK::DCMTK
    )

    ctmri_configure_target(ctmri-dicom)
endif()

# --------------------------------------------------
# Workstation application
# --------------------------------------------------

if(CTMRI_BUILD_APP)
    add_executable(ctmri-workstation
        src/main.cpp
    )

    target_include_directories(ctmri-workstation
        PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/include"
    )

    target_link_libraries(ctmri-workstation
        PRIVATE
            Vishwakarma::Graphics
    )

    if(TARGET ctmri-dicom)
        target_link_libraries(ctmri-workstation
            PRIVATE
                ctmri-dicom
        )
    endif()

    ctmri_configure_target(ctmri-workstation)
endif()

# --------------------------------------------------
# Tests
# --------------------------------------------------

if(CTMRI_BUILD_TESTS)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.8.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")

    enable_testing()
    add_subdirectory(tests)
endif()