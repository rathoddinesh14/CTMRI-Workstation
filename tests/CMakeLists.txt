add_executable(ctmri-tests
    test_main.cpp
)

target_compile_features(ctmri-tests PRIVATE cxx_std_20)

set_target_properties(ctmri-tests PROPERTIES
    CXX_EXTENSIONS OFF
)

if(MSVC)
    target_compile_options(ctmri-tests PRIVATE /W4)
else()
    target_compile_options(ctmri-tests PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

add_test(
    NAME ctmri-smoke-test
    COMMAND ctmri-tests
)

add_executable(ctmri-dicom-tests
    dicom_metadata_reader_tests.cpp
)

target_link_libraries(ctmri-dicom-tests
    PRIVATE
        ctmri-dicom
)

target_compile_features(ctmri-dicom-tests PRIVATE cxx_std_20)

set_target_properties(ctmri-dicom-tests PROPERTIES
    CXX_EXTENSIONS OFF
)

if(MSVC)
    target_compile_options(ctmri-dicom-tests PRIVATE /W4)
else()
    target_compile_options(ctmri-dicom-tests PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

add_test(
    NAME ctmri-dicom-metadata-tests
    COMMAND ctmri-dicom-tests
)

add_executable(ctmri-dicom-pixel-tests
    dicom_pixel_data_reader_tests.cpp
)

target_link_libraries(ctmri-dicom-pixel-tests
    PRIVATE
        ctmri-dicom
)

target_compile_features(ctmri-dicom-pixel-tests PRIVATE cxx_std_20)

set_target_properties(ctmri-dicom-pixel-tests PROPERTIES
    CXX_EXTENSIONS OFF
)

if(MSVC)
    target_compile_options(ctmri-dicom-pixel-tests PRIVATE /W4)
else()
    target_compile_options(ctmri-dicom-pixel-tests PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

add_test(
    NAME ctmri-dicom-pixel-data-tests
    COMMAND ctmri-dicom-pixel-tests
)
