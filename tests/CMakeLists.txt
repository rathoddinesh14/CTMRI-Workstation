# Catch2 provides Catch.cmake for automatic test discovery.
include(Catch)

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

# Add this target alongside the existing DICOM Catch2 test targets.
add_executable(ctmri-dicom-grouping-tests
    dicom_study_series_grouper_tests.cpp
)
target_link_libraries(ctmri-dicom-grouping-tests
    PRIVATE
        Catch2::Catch2WithMain
        ctmri-dicom
)
ctmri_configure_target(ctmri-dicom-grouping-tests)
catch_discover_tests(ctmri-dicom-grouping-tests)