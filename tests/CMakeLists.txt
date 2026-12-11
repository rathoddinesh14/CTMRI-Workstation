# Catch2 provides Catch.cmake for automatic test discovery.
include(Catch)

add_executable(ctmri-smoke-tests
    test_main.cpp
)
target_link_libraries(ctmri-smoke-tests
    PRIVATE
        Catch2::Catch2WithMain
)
ctmri_configure_target(ctmri-smoke-tests)
catch_discover_tests(ctmri-smoke-tests)

add_executable(ctmri-dicom-metadata-tests
    dicom_metadata_reader_tests.cpp
)
target_link_libraries(ctmri-dicom-metadata-tests
    PRIVATE
        Catch2::Catch2WithMain
        ctmri-dicom
)
ctmri_configure_target(ctmri-dicom-metadata-tests)
catch_discover_tests(ctmri-dicom-metadata-tests)

add_executable(ctmri-dicom-pixel-tests
    dicom_pixel_data_reader_tests.cpp
)
target_link_libraries(ctmri-dicom-pixel-tests
    PRIVATE
        Catch2::Catch2WithMain
        ctmri-dicom
)
ctmri_configure_target(ctmri-dicom-pixel-tests)
catch_discover_tests(ctmri-dicom-pixel-tests)