#include <ctmri/dicom/DicomPixelDataReader.hpp>

#include <dcmtk/dcmdata/dctk.h>
#include <dcmtk/dcmdata/dcxfer.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <new>
#include <string>
#include <vector>

namespace ctmri::dicom {
namespace {

bool readRequiredUint16(
    DcmDataset& dataset,
    const DcmTagKey& tag,
    const char* name,
    std::uint16_t& value,
    std::string& error
) {
    Uint16 raw = 0;
    const OFCondition condition = dataset.findAndGetUint16(tag, raw);
    if (condition.bad()) {
        error = std::string("Missing or invalid required DICOM attribute ") +
                name + ": " + condition.text();
        return false;
    }
    value = raw;
    return true;
}

bool readOptionalDecimal(
    DcmDataset& dataset,
    const DcmTagKey& tag,
    const char* name,
    double defaultValue,
    double& value,
    std::string& error
) {
    Float64 raw = defaultValue;
    const OFCondition condition = dataset.findAndGetFloat64(tag, raw);
    if (condition.bad()) {
        if (condition == EC_TagNotFound) {
            value = defaultValue;
            return true;
        }
        error = std::string("Invalid DICOM attribute ") + name + ": " +
                condition.text();
        return false;
    }
    if (!std::isfinite(raw)) {
        error = std::string("Non-finite value in DICOM attribute ") + name + ".";
        return false;
    }
    value = raw;
    return true;
}

std::int32_t decodeSample(
    std::uint32_t raw,
    std::uint16_t bitsStored,
    std::uint16_t highBit,
    bool isSigned
) {
    const std::uint16_t shift =
        static_cast<std::uint16_t>(highBit + 1U - bitsStored);
    const std::uint64_t mask =
        (std::uint64_t{1} << bitsStored) - std::uint64_t{1};
    const std::uint64_t sample =
        (static_cast<std::uint64_t>(raw) >> shift) & mask;

    if (!isSigned) {
        return static_cast<std::int32_t>(sample);
    }

    const std::uint64_t signBit = std::uint64_t{1} << (bitsStored - 1U);
    if ((sample & signBit) != 0U) {
        const std::int64_t signedValue =
            static_cast<std::int64_t>(sample) -
            static_cast<std::int64_t>(std::uint64_t{1} << bitsStored);
        return static_cast<std::int32_t>(signedValue);
    }
    return static_cast<std::int32_t>(sample);
}

} // namespace

DicomPixelDataReadResult DicomPixelDataReader::read(
    const std::filesystem::path& filePath
) const {
    DicomPixelDataReadResult result;

    if (filePath.empty()) {
        result.error = "No DICOM file path was provided.";
        return result;
    }

    std::error_code filesystemError;
    if (!std::filesystem::is_regular_file(filePath, filesystemError)) {
        result.error = "DICOM file does not exist or is not a regular file: " +
                       filePath.string();
        return result;
    }

    DcmFileFormat fileFormat;
    const OFCondition loadCondition =
        fileFormat.loadFile(filePath.string().c_str());
    if (loadCondition.bad()) {
        result.error = "Unable to read DICOM file '" + filePath.string() +
                       "': " + loadCondition.text();
        return result;
    }

    DcmDataset* dataset = fileFormat.getDataset();
    if (dataset == nullptr) {
        result.error = "DICOM file contains no dataset.";
        return result;
    }

    const DcmXfer transferSyntax(dataset->getOriginalXfer());
    if (transferSyntax.isEncapsulated()) {
        result.error = std::string("Unsupported compressed DICOM transfer syntax: ") +
                       transferSyntax.getXferName();
        return result;
    }

    auto& pixels = result.pixelData;

    if (!readRequiredUint16(
            *dataset, DCM_Rows, "Rows", pixels.rows, result.error) ||
        !readRequiredUint16(
            *dataset, DCM_Columns, "Columns", pixels.columns, result.error) ||
        !readRequiredUint16(
            *dataset, DCM_BitsAllocated, "BitsAllocated",
            pixels.bitsAllocated, result.error) ||
        !readRequiredUint16(
            *dataset, DCM_BitsStored, "BitsStored",
            pixels.bitsStored, result.error) ||
        !readRequiredUint16(
            *dataset, DCM_HighBit, "HighBit",
            pixels.highBit, result.error) ||
        !readRequiredUint16(
            *dataset, DCM_PixelRepresentation, "PixelRepresentation",
            pixels.pixelRepresentation, result.error)) {
        return result;
    }

    if (pixels.rows == 0 || pixels.columns == 0) {
        result.error = "Rows and Columns must both be greater than zero.";
        return result;
    }

    if (pixels.bitsAllocated != 8 && pixels.bitsAllocated != 16) {
        result.error = "Only 8-bit and 16-bit allocated pixel data is supported.";
        return result;
    }

    if (pixels.bitsStored == 0 ||
        pixels.bitsStored > pixels.bitsAllocated ||
        pixels.highBit >= pixels.bitsAllocated ||
        pixels.highBit + 1U < pixels.bitsStored) {
        result.error = "Invalid BitsAllocated, BitsStored, or HighBit combination.";
        return result;
    }

    if (pixels.pixelRepresentation > 1) {
        result.error = "PixelRepresentation must be 0 (unsigned) or 1 (signed).";
        return result;
    }

    Uint16 samplesPerPixel = 0;
    if (dataset->findAndGetUint16(DCM_SamplesPerPixel, samplesPerPixel).bad()) {
        result.error = "Missing or invalid required DICOM attribute SamplesPerPixel.";
        return result;
    }
    if (samplesPerPixel != 1) {
        result.error = "Only monochrome DICOM images with SamplesPerPixel=1 are supported.";
        return result;
    }

    OFString photometric;
    if (dataset->findAndGetOFStringArray(
            DCM_PhotometricInterpretation, photometric).bad()) {
        result.error =
            "Missing or invalid required DICOM attribute PhotometricInterpretation.";
        return result;
    }
    const std::string photometricValue(photometric.c_str());
    if (photometricValue != "MONOCHROME1" &&
        photometricValue != "MONOCHROME2") {
        result.error = "Only MONOCHROME1 and MONOCHROME2 images are supported.";
        return result;
    }

    OFString frames;
    if (dataset->findAndGetOFStringArray(DCM_NumberOfFrames, frames).good() &&
        std::string(frames.c_str()) != "1") {
        result.error = "Multi-frame DICOM images are not supported by this reader.";
        return result;
    }

    OFString modality;
    if (dataset->findAndGetOFStringArray(
            DCM_Modality, modality).bad()) {
        result.error =
            "Missing or invalid required DICOM attribute Modality.";
        return result;
    }
    pixels.modality = modality.c_str();

    const std::size_t sampleCount =
        static_cast<std::size_t>(pixels.rows) *
        static_cast<std::size_t>(pixels.columns);
    if (sampleCount > pixels.storedValues.max_size()) {
        result.error = "DICOM image dimensions exceed the supported pixel buffer size.";
        return result;
    }

    std::vector<std::uint32_t> rawValues;
    try {
        rawValues.resize(sampleCount);
    } catch (const std::bad_alloc&) {
        result.error = "Unable to allocate memory for DICOM PixelData.";
        return result;
    }

    if (pixels.bitsAllocated == 8) {
        const Uint8* data = nullptr;
        unsigned long count = 0;
        const OFCondition condition =
            dataset->findAndGetUint8Array(DCM_PixelData, data, &count);
        if (condition.bad() || data == nullptr ||
            count < static_cast<unsigned long>(sampleCount)) {
            result.error = "Missing, unreadable, or truncated 8-bit PixelData.";
            return result;
        }
        for (std::size_t i = 0; i < sampleCount; ++i) {
            rawValues[i] = data[i];
        }
    } else {
        const Uint16* data = nullptr;
        unsigned long count = 0;
        const OFCondition condition =
            dataset->findAndGetUint16Array(DCM_PixelData, data, &count);
        if (condition.bad() || data == nullptr ||
            count < static_cast<unsigned long>(sampleCount)) {
            result.error = "Missing, unreadable, or truncated 16-bit PixelData.";
            return result;
        }
        for (std::size_t i = 0; i < sampleCount; ++i) {
            rawValues[i] = data[i];
        }
    }

    try {
        pixels.storedValues.resize(sampleCount);
        pixels.modalityValues.resize(sampleCount);
    } catch (const std::bad_alloc&) {
        result.error = "Unable to allocate memory for decoded DICOM pixels.";
        return result;
    }

    for (std::size_t i = 0; i < sampleCount; ++i) {
        pixels.storedValues[i] = decodeSample(
            rawValues[i],
            pixels.bitsStored,
            pixels.highBit,
            pixels.pixelRepresentation == 1);
    }

    double slope = 1.0;
    double intercept = 0.0;
    if (pixels.modality == "CT") {
        if (!readOptionalDecimal(
                *dataset, DCM_RescaleSlope, "RescaleSlope",
                1.0, slope, result.error) ||
            !readOptionalDecimal(
                *dataset, DCM_RescaleIntercept, "RescaleIntercept",
                0.0, intercept, result.error)) {
            return result;
        }
        if (slope == 0.0) {
            result.error = "RescaleSlope must not be zero for CT images.";
            return result;
        }
    }

    for (std::size_t i = 0; i < sampleCount; ++i) {
        const double stored = static_cast<double>(pixels.storedValues[i]);
        pixels.modalityValues[i] =
            pixels.modality == "CT" ? stored * slope + intercept : stored;
    }

    return result;
}

} // namespace ctmri::dicom
