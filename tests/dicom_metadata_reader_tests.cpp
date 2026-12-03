#include <ctmri/dicom/DicomMetadataReader.hpp>

#include <dcmtk/dcmdata/dctk.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int failures = 0;
std::filesystem::path fixtureDirectory;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        ++failures;
    }
}

std::filesystem::path makeFixturePath(const char* name) {
    return fixtureDirectory / name;
}

bool writeValidDicom(
    const std::filesystem::path& path,
    const char* pixelSpacing = "0.75\\0.80",
    const char* imageOrientation = "1\\0\\0\\0\\1\\0"
) {
    DcmFileFormat file;
    DcmDataset* dataset = file.getDataset();

    dataset->putAndInsertString(DCM_SOPClassUID, UID_CTImageStorage);
    dataset->putAndInsertString(DCM_SOPInstanceUID, "1.2.3.4.5.6.7");
    dataset->putAndInsertString(DCM_StudyInstanceUID, "1.2.3.4.5");
    dataset->putAndInsertString(DCM_SeriesInstanceUID, "1.2.3.4.5.1");
    dataset->putAndInsertString(DCM_Modality, "CT");
    dataset->putAndInsertUint16(DCM_Rows, 512);
    dataset->putAndInsertUint16(DCM_Columns, 256);
    dataset->putAndInsertString(DCM_PixelSpacing, pixelSpacing);
    dataset->putAndInsertString(
        DCM_ImageOrientationPatient, imageOrientation);
    dataset->putAndInsertString(DCM_ImagePositionPatient, "-120.0\\-90.0\\45.5");
    dataset->putAndInsertString(DCM_StudyDate, "20261201");
    dataset->putAndInsertString(DCM_SeriesDescription, "Synthetic CT slice");

    return file.saveFile(
        path.string().c_str(), EXS_LittleEndianExplicit).good();
}

void testReadsRequiredMetadata() {
    const auto path = makeFixturePath("ctmri_metadata_valid.dcm");
    expect(writeValidDicom(path), "synthetic DICOM fixture should be written");

    const ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);

    expect(static_cast<bool>(result), "valid DICOM should be accepted");
    if (result) {
        expect(result.metadata.modality == "CT", "modality should be CT");
        expect(result.metadata.rows == 512, "rows should be 512");
        expect(result.metadata.columns == 256, "columns should be 256");
        expect(result.metadata.pixelSpacingMm[0] == 0.75,
               "row pixel spacing should be 0.75 mm");
        expect(result.metadata.pixelSpacingMm[1] == 0.80,
               "column pixel spacing should be 0.80 mm");
        expect(result.metadata.imagePositionPatient.has_value(),
               "image position should be extracted when present");
        expect(result.metadata.sopInstanceUid.has_value(),
               "SOP instance UID should be extracted when present");
    }

    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

void testReadsPaddedDecimalValues() {
    const auto path = makeFixturePath("ctmri_metadata_padded_decimals.dcm");
    expect(writeValidDicom(path, "0.75 \\ 0.80"),
           "padded-decimal DICOM fixture should be written");

    const ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);
    expect(static_cast<bool>(result),
           "decimal components padded with spaces should be accepted");
    if (result) {
        expect(result.metadata.pixelSpacingMm[0] == 0.75,
               "padded row pixel spacing should be parsed");
        expect(result.metadata.pixelSpacingMm[1] == 0.80,
               "padded column pixel spacing should be parsed");
    }
}

void testRejectsMalformedDecimalValue() {
    const auto path = makeFixturePath("ctmri_metadata_invalid_decimal.dcm");
    expect(writeValidDicom(path, "0.75\\invalid"),
           "invalid-decimal DICOM fixture should be written");

    const ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);
    expect(!static_cast<bool>(result),
           "malformed decimal components should be rejected");
    expect(result.error.find("PixelSpacing") != std::string::npos,
           "malformed decimal error should identify PixelSpacing");
}

void testRejectsInvalidImageOrientation() {
    const ctmri::dicom::DicomMetadataReader reader;

    const auto nonUnitPath =
        makeFixturePath("ctmri_metadata_non_unit_orientation.dcm");
    expect(writeValidDicom(nonUnitPath, "0.75\\0.80", "2\\0\\0\\0\\1\\0"),
           "non-unit orientation DICOM fixture should be written");
    const auto nonUnitResult = reader.read(nonUnitPath);
    expect(!static_cast<bool>(nonUnitResult),
           "non-unit orientation direction cosines should be rejected");
    expect(nonUnitResult.error.find("ImageOrientationPatient") !=
               std::string::npos,
           "invalid orientation error should identify ImageOrientationPatient");

    const auto nonOrthogonalPath =
        makeFixturePath("ctmri_metadata_non_orthogonal_orientation.dcm");
    expect(writeValidDicom(
               nonOrthogonalPath, "0.75\\0.80", "1\\0\\0\\0.5\\0.5\\0"),
           "non-orthogonal orientation DICOM fixture should be written");
    const auto nonOrthogonalResult = reader.read(nonOrthogonalPath);
    expect(!static_cast<bool>(nonOrthogonalResult),
           "non-orthogonal direction cosines should be rejected");
    expect(nonOrthogonalResult.error.find("ImageOrientationPatient") !=
               std::string::npos,
           "invalid orientation error should identify ImageOrientationPatient");
}

void testRejectsMissingFile() {
    const ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(
        makeFixturePath("ctmri_file_that_does_not_exist.dcm"));

    expect(!static_cast<bool>(result), "missing file should be rejected");
    expect(!result.error.empty(), "missing file should provide an actionable error");
}

void testRejectsMalformedFile() {
    const auto path = makeFixturePath("ctmri_metadata_malformed.dcm");
    {
        std::ofstream output(path);
        output << "this is not a DICOM file";
    }

    const ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);
    expect(!static_cast<bool>(result), "malformed file should be rejected");
    expect(result.error.find(path.string()) != std::string::npos,
           "malformed-file error should include the input path");

    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

void testRejectsMissingRequiredTag() {
    const auto path = makeFixturePath("ctmri_metadata_missing_tag.dcm");
    DcmFileFormat file;
    DcmDataset* dataset = file.getDataset();
    dataset->putAndInsertString(DCM_StudyInstanceUID, "1.2.3");
    dataset->putAndInsertString(DCM_SeriesInstanceUID, "1.2.3.1");
    // Modality is deliberately omitted.
    file.saveFile(path.string().c_str(), EXS_LittleEndianExplicit);

    const ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);
    expect(!static_cast<bool>(result), "missing required tag should be rejected");
    expect(result.error.find("Modality") != std::string::npos,
           "missing-tag error should identify Modality");

    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

} // namespace

int main() {
    const auto timestamp =
        std::chrono::steady_clock::now().time_since_epoch().count();
    fixtureDirectory = std::filesystem::temp_directory_path() /
        ("ctmri_dicom_tests_" + std::to_string(timestamp));
    std::filesystem::create_directories(fixtureDirectory);

    testReadsRequiredMetadata();
    testReadsPaddedDecimalValues();
    testRejectsMalformedDecimalValue();
    testRejectsInvalidImageOrientation();
    testRejectsMissingFile();
    testRejectsMalformedFile();
    testRejectsMissingRequiredTag();

    std::error_code ignored;
    std::filesystem::remove_all(fixtureDirectory, ignored);

    if (failures != 0) {
        std::cerr << failures << " DICOM metadata test(s) failed.\n";
        return EXIT_FAILURE;
    }

    std::cout << "All DICOM metadata tests passed.\n";
    return EXIT_SUCCESS;
}
