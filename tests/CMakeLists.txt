# --------------------------------------------------
# Test configuration
# --------------------------------------------------

function(ctmri_add_test test_source)
    get_filename_component(test_name "${test_source}" NAME_WE)

    string(REPLACE "_" "-" test_target "${test_name}")

    add_executable(${test_target}
        "${test_source}"
    )

    target_include_directories(${test_target}
        PRIVATE
            "${PROJECT_SOURCE_DIR}/include"
    )

    # Link project libraries when available.
    if(TARGET ctmri-dicom)
        target_link_libraries(${test_target}
            PRIVATE
                ctmri-dicom
        )
    endif()

    ctmri_configure_target(${test_target})

    add_test(
        NAME ${test_target}
        COMMAND ${test_target}
    )
endfunction()

# --------------------------------------------------
# Smoke test
# --------------------------------------------------

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/test_main.cpp")
    add_executable(ctmri-tests
        test_main.cpp
    )

    ctmri_configure_target(ctmri-tests)

    add_test(
        NAME ctmri-smoke-test
        COMMAND ctmri-tests
    )
endif()

# --------------------------------------------------
# Automatically discover test files
# --------------------------------------------------

file(GLOB_RECURSE CTMRI_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*_tests.cpp"
)

foreach(test_source IN LISTS CTMRI_TEST_SOURCES)
    ctmri_add_test("${test_source}")
endforeach()