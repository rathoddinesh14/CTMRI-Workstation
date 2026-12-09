#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ctmri::dicom {

struct DicomPixelData {
    std::uint16_t rows = 0;
    std::uint16_t columns = 0;
    std::uint16_t bitsAllocated = 0;
    std::uint16_t bitsStored = 0;
    std::uint16_t highBit = 0;
    std::uint16_t pixelRepresentation = 0;

    std::string modality;

    // Values after extracting BitsStored and applying signed representation.
    // CT values are in HU after the modality rescale; other modalities retain
    // their stored intensity values.
    std::vector<std::int32_t> storedValues;
    std::vector<double> modalityValues;
};

} // namespace ctmri::dicom
