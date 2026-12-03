#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace ctmri::dicom {

struct DicomMetadata {
    std::string studyInstanceUid;
    std::string seriesInstanceUid;
    std::string modality;
    std::uint16_t rows = 0;
    std::uint16_t columns = 0;

    // DICOM PixelSpacing order: row spacing, then column spacing (millimetres).
    std::array<double, 2> pixelSpacingMm{};

    // Six direction cosines: first row direction (3), then column direction (3).
    std::array<double, 6> imageOrientationPatient{};

    std::optional<std::string> sopInstanceUid;
    std::optional<std::array<double, 3>> imagePositionPatient;
    std::optional<std::string> studyDate;
    std::optional<std::string> seriesDescription;
};

} // namespace ctmri::dicom
