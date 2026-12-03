#pragma once

#include <ctmri/dicom/DicomMetadata.hpp>

#include <filesystem>
#include <string>

namespace ctmri::dicom {

struct DicomReadResult {
    DicomMetadata metadata{};
    std::string error;

    [[nodiscard]] explicit operator bool() const noexcept {
        return error.empty();
    }
};

class DicomMetadataReader {
public:
    // Reads one DICOM instance. This reader intentionally does not decode pixels.
    [[nodiscard]] DicomReadResult read(const std::filesystem::path& filePath) const;
};

} // namespace ctmri::dicom
