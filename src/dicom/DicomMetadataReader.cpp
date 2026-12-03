#include <ctmri/dicom/DicomMetadataReader.hpp>

#include <dcmtk/dcmdata/dctk.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ctmri::dicom {
namespace {

std::string trimDicomPadding(std::string value) {
    const auto isPadding = [](unsigned char ch) {
        return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
    };

    const auto first =
        std::find_if_not(value.begin(), value.end(), isPadding);
    const auto last =
        std::find_if_not(value.rbegin(), value.rend(), isPadding).base();

    if (first >= last) {
        return {};
    }

    return std::string(first, last);
}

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
        token = trimDicomPadding(std::move(token));
        if (token.empty()) {
            error = std::string(
                "Empty numeric component in DICOM attribute ") +
                    tagName + ".";
            return false;
        }

        try {
            std::size_t parsed = 0;
            const double value = std::stod(token, &parsed);
            if (parsed != token.size() || !std::isfinite(value)) {
                throw std::invalid_argument("Invalid decimal");
            }
            values.push_back(value);
        } catch (const std::exception&) {
            error = std::string(
                "Invalid numeric value in DICOM attribute ") +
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

bool validateImageOrientation(
    const std::array<double, 6>& orientation,
    std::string& error
) {
    constexpr double tolerance = 1.0e-4;

    const auto dot = [&orientation](std::size_t lhs, std::size_t rhs) {
        return orientation[lhs] * orientation[rhs] +
               orientation[lhs + 1] * orientation[rhs + 1] +
               orientation[lhs + 2] * orientation[rhs + 2];
    };

    const double rowNormSquared = dot(0, 0);
    const double columnNormSquared = dot(3, 3);
    const double rowColumnDot = dot(0, 3);

    if (std::abs(rowNormSquared - 1.0) > tolerance ||
        std::abs(columnNormSquared - 1.0) > tolerance ||
        std::abs(rowColumnDot) > tolerance) {
        error =
            "ImageOrientationPatient must contain two unit, "
            "orthogonal direction cosines.";
        return false;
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
            metadata.imageOrientationPatient.size(), result.error) ||
        !validateImageOrientation(
            metadata.imageOrientationPatient, result.error)) {
        return result;
    }

    metadata.sopInstanceUid = readOptionalString(*dataset, DCM_SOPInstanceUID);
    metadata.studyDate = readOptionalString(*dataset, DCM_StudyDate);
    metadata.seriesDescription =
        readOptionalString(*dataset, DCM_SeriesDescription);

    OFString rawPosition;
    const OFCondition positionCondition =
        dataset->findAndGetOFStringArray(
            DCM_ImagePositionPatient, rawPosition);
    if (positionCondition.good()) {
        std::vector<double> positionValues;
        if (!parseDecimalValues(
                rawPosition, 3, "ImagePositionPatient",
                positionValues, result.error)) {
            return result;
        }

        metadata.imagePositionPatient = std::array<double, 3>{
            positionValues[0], positionValues[1], positionValues[2]
        };
    } else if (dataset->tagExists(DCM_ImagePositionPatient)) {
        result.error =
            "Invalid DICOM attribute ImagePositionPatient (" +
            std::string(positionCondition.text()) + ").";
        return result;
    }

    return result;
}

} // namespace ctmri::dicom
