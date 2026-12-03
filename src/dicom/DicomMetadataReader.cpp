#include <ctmri/dicom/DicomMetadataReader.hpp>

#include <dcmtk/dcmdata/dctk.h>

#include <array>
#include <cmath>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace ctmri::dicom {
namespace {

bool readRequiredString(
    DcmDataset& dataset,
    const DcmTagKey& tag,
    const char* tagName,
    std::string& output,
    std::string& error
) {
    OFString value;
    const OFCondition condition = dataset.findAndGetOFStringArray(tag, value);
    if (condition.bad() || value.empty()) {
        error = std::string("Missing or invalid required DICOM attribute ") +
                tagName + " (" + condition.text() + ").";
        return false;
    }

    output.assign(value.c_str());
    return true;
}

bool parseDecimalValues(
    const OFString& raw,
    std::size_t expectedCount,
    const char* tagName,
    std::vector<double>& values,
    std::string& error
) {
    std::stringstream stream(raw.c_str());
    std::string token;

    while (std::getline(stream, token, '\\')) {
        try {
            std::size_t parsed = 0;
            const double value = std::stod(token, &parsed);
            if (parsed != token.size() || !std::isfinite(value)) {
                throw std::invalid_argument("not a finite decimal");
            }
            values.push_back(value);
        } catch (const std::exception&) {
            error = std::string("Invalid numeric value in DICOM attribute ") +
                    tagName + ".";
            return false;
        }
    }

    if (values.size() != expectedCount) {
        error = std::string("DICOM attribute ") + tagName + " must contain " +
                std::to_string(expectedCount) + " values; found " +
                std::to_string(values.size()) + ".";
        return false;
    }

    return true;
}

bool readDecimalArray(
    DcmDataset& dataset,
    const DcmTagKey& tag,
    const char* tagName,
    double* output,
    std::size_t count,
    std::string& error
) {
    OFString raw;
    const OFCondition condition = dataset.findAndGetOFStringArray(tag, raw);
    if (condition.bad()) {
        error = std::string("Missing required DICOM attribute ") + tagName +
                " (" + condition.text() + ").";
        return false;
    }

    std::vector<double> values;
    if (!parseDecimalValues(raw, count, tagName, values, error)) {
        return false;
    }

    for (std::size_t i = 0; i < count; ++i) {
        output[i] = values[i];
    }
    return true;
}

std::optional<std::string> readOptionalString(
    DcmDataset& dataset,
    const DcmTagKey& tag
) {
    OFString value;
    if (dataset.findAndGetOFStringArray(tag, value).good() && !value.empty()) {
        return std::string(value.c_str());
    }
    return std::nullopt;
}

} // namespace

DicomReadResult DicomMetadataReader::read(
    const std::filesystem::path& filePath
) const {
    DicomReadResult result;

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
    const OFCondition loadCondition = fileFormat.loadFile(filePath.string().c_str());
    if (loadCondition.bad()) {
        result.error = "Unable to read DICOM file '" + filePath.string() +
                       "': " + loadCondition.text();
        return result;
    }

    DcmDataset* dataset = fileFormat.getDataset();
    if (dataset == nullptr) {
        result.error = "DICOM file contains no dataset: " + filePath.string();
        return result;
    }

    auto& metadata = result.metadata;
    if (!readRequiredString(
            *dataset, DCM_StudyInstanceUID, "StudyInstanceUID",
            metadata.studyInstanceUid, result.error) ||
        !readRequiredString(
            *dataset, DCM_SeriesInstanceUID, "SeriesInstanceUID",
            metadata.seriesInstanceUid, result.error) ||
        !readRequiredString(
            *dataset, DCM_Modality, "Modality",
            metadata.modality, result.error)) {
        return result;
    }

    OFCondition condition = dataset->findAndGetUint16(DCM_Rows, metadata.rows);
    if (condition.bad() || metadata.rows == 0) {
        result.error = "Missing or invalid required DICOM attribute Rows.";
        return result;
    }

    condition = dataset->findAndGetUint16(DCM_Columns, metadata.columns);
    if (condition.bad() || metadata.columns == 0) {
        result.error = "Missing or invalid required DICOM attribute Columns.";
        return result;
    }

    if (!readDecimalArray(
            *dataset, DCM_PixelSpacing, "PixelSpacing",
            metadata.pixelSpacingMm.data(), metadata.pixelSpacingMm.size(),
            result.error)) {
        return result;
    }

    if (metadata.pixelSpacingMm[0] <= 0.0 ||
        metadata.pixelSpacingMm[1] <= 0.0) {
        result.error = "PixelSpacing values must both be greater than zero.";
        return result;
    }

    if (!readDecimalArray(
            *dataset, DCM_ImageOrientationPatient, "ImageOrientationPatient",
            metadata.imageOrientationPatient.data(),
            metadata.imageOrientationPatient.size(), result.error)) {
        return result;
    }

    metadata.sopInstanceUid = readOptionalString(*dataset, DCM_SOPInstanceUID);
    metadata.studyDate = readOptionalString(*dataset, DCM_StudyDate);
    metadata.seriesDescription =
        readOptionalString(*dataset, DCM_SeriesDescription);

    OFString rawPosition;
    if (dataset->findAndGetOFStringArray(
            DCM_ImagePositionPatient, rawPosition).good()) {
        std::vector<double> positionValues;
        if (!parseDecimalValues(
                rawPosition, 3, "ImagePositionPatient",
                positionValues, result.error)) {
            return result;
        }

        metadata.imagePositionPatient = std::array<double, 3>{
            positionValues[0], positionValues[1], positionValues[2]
        };
    }

    return result;
}

} // namespace ctmri::dicom
