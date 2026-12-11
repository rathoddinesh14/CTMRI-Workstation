#pragma once

#include <ctmri/dicom/DicomPixelData.hpp>

#include <filesystem>
#include <string>

namespace ctmri::dicom {

struct DicomPixelDataReadResult {
    DicomPixelData pixelData{};
    std::string error;

    [[nodiscard]] explicit operator bool() const noexcept {
        return error.empty();
    }
};

class DicomPixelDataReader {
public:
    // Reads a single-frame, monochrome, uncompressed DICOM image.
    // Supports 8-bit and 16-bit allocated integer pixel data.
    [[nodiscard]] DicomPixelDataReadResult read(
        const std::filesystem::path& filePath
    ) const;
};

} // namespace ctmri::dicom
