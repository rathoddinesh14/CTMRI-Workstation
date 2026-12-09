#include <ctmri/dicom/DicomPixelDataReader.hpp>

#include <dcmtk/dcmdata/dctk.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

int failures = 0;
std::filesystem::path fixtureDirectory;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        ++failures;
    }
}

std::filesystem::path fixture(const char* name) {
    return fixtureDirectory / name;
}

bool writeBaseDicom(
    const std::filesystem::path& path,
    Uint16 bitsAllocated,
    Uint16 bitsStored,
    Uint16 highBit,
    Uint16 pixelRepresentation,
    const Uint16* words,
    unsigned long wordCount,
    const char* modality = "CT",
    const char* slope = "1",
    const char* intercept = "0"
) {
    DcmFileFormat file;
    DcmDataset* dataset = file.getDataset();

    dataset->putAndInsertString(DCM_SOPClassUID, UID_CTImageStorage);
    dataset->putAndInsertString(DCM_SOPInstanceUID, "1.2.3.4.1");
    dataset->putAndInsertString(DCM_StudyInstanceUID, "1.2.3.1");
    dataset->putAndInsertString(DCM_SeriesInstanceUID, "1.2.3.2");
    dataset->putAndInsertString(DCM_Modality, modality);
    dataset->putAndInsertUint16(DCM_Rows, 2);
    dataset->putAndInsertUint16(DCM_Columns, 2);
    dataset->putAndInsertUint16(DCM_SamplesPerPixel, 1);
    dataset->putAndInsertString(DCM_PhotometricInterpretation, "MONOCHROME2");
    dataset->putAndInsertUint16(DCM_BitsAllocated, bitsAllocated);
    dataset->putAndInsertUint16(DCM_BitsStored, bitsStored);
    dataset->putAndInsertUint16(DCM_HighBit, highBit);
    dataset->putAndInsertUint16(DCM_PixelRepresentation, pixelRepresentation);

    if (slope != nullptr) {
        dataset->putAndInsertString(DCM_RescaleSlope, slope);
    }
    if (intercept != nullptr) {
        dataset->putAndInsertString(DCM_RescaleIntercept, intercept);
    }

    dataset->putAndInsertUint16Array(DCM_PixelData, words, wordCount);
    return file.saveFile(
        path.string().c_str(), EXS_LittleEndianExplicit).good();
}

void testReadsUnsigned16BitPixels() {
    const Uint16 words[] = {0, 100, 200, 65535};
    const auto path = fixture("unsigned16.dcm");

    expect(writeBaseDicom(path, 16, 16, 15, 0, words, 4),
           "unsigned 16-bit fixture should be written");

    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    expect(static_cast<bool>(result), "unsigned 16-bit image should decode");
    if (result) {
        const std::vector<std::int32_t> expected{0, 100, 200, 65535};
        expect(result.pixelData.rows == 2, "rows should be 2");
        expect(result.pixelData.columns == 2, "columns should be 2");
        expect(result.pixelData.storedValues == expected,
               "unsigned 16-bit values should be preserved");
    }
}

void testDecodesSignedTwelveBitPixelsAndCtRescale() {
    const Uint16 words[] = {0x0000, 0x07FF, 0x0800, 0x0FFF};
    const auto path = fixture("signed12_ct.dcm");

    expect(writeBaseDicom(
               path, 16, 12, 11, 1, words, 4, "CT", "2", "-1024"),
           "signed 12-bit CT fixture should be written");

    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    expect(static_cast<bool>(result), "signed 12-bit CT image should decode");
    if (result) {
        const std::vector<std::int32_t> expectedStored{
            0, 2047, -2048, -1
        };
        const std::vector<double> expectedModality{
            -1024.0, 3070.0, -5120.0, -1026.0
        };

        expect(result.pixelData.storedValues == expectedStored,
               "12-bit signed samples should be sign-extended correctly");
        expect(result.pixelData.modalityValues.size() == 4,
               "four CT modality values should be returned");
        if (result.pixelData.modalityValues.size() == 4) {
            for (std::size_t i = 0; i < 4; ++i) {
                expect(std::abs(
                    result.pixelData.modalityValues[i] -
                    expectedModality[i]) < 1.0e-9,
                    "CT rescale should apply slope and intercept");
            }
        }
    }
}

void testDoesNotApplyCtRescaleToMri() {
    const Uint16 words[] = {0, 10, 20, 30};
    const auto path = fixture("mri_identity.dcm");

    expect(writeBaseDicom(
               path, 16, 16, 15, 0, words, 4, "MR", "3", "-100"),
           "MRI fixture should be written");

    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    expect(static_cast<bool>(result), "MRI image should decode");
    if (result) {
        const std::vector<double> expected{0.0, 10.0, 20.0, 30.0};
        expect(result.pixelData.modalityValues == expected,
               "MRI values should remain stored intensity values");
    }
}

void testRejectsUnsupportedBitsAllocated() {
    const Uint16 words[] = {0, 1, 2, 3};
    const auto path = fixture("unsupported_bits.dcm");

    expect(writeBaseDicom(path, 32, 16, 15, 0, words, 4),
           "unsupported-bit-depth fixture should be written");

    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    expect(!static_cast<bool>(result),
           "unsupported BitsAllocated should be rejected");
    expect(result.error.find("8-bit and 16-bit") != std::string::npos,
           "unsupported bit-depth error should be actionable");
}

void testRejectsMissingFile() {
    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(fixture("missing.dcm"));
    expect(!static_cast<bool>(result), "missing DICOM file should be rejected");
    expect(!result.error.empty(), "missing file should return an error");
}

} // namespace

int main() {
    const auto timestamp =
        std::chrono::steady_clock::now().time_since_epoch().count();
    fixtureDirectory = std::filesystem::temp_directory_path() /
        ("ctmri_pixel_tests_" + std::to_string(timestamp));
    std::filesystem::create_directories(fixtureDirectory);

    testReadsUnsigned16BitPixels();
    testDecodesSignedTwelveBitPixelsAndCtRescale();
    testDoesNotApplyCtRescaleToMri();
    testRejectsUnsupportedBitsAllocated();
    testRejectsMissingFile();

    std::error_code ignored;
    std::filesystem::remove_all(fixtureDirectory, ignored);

    if (failures != 0) {
        std::cerr << failures << " DICOM pixel test(s) failed.\n";
        return EXIT_FAILURE;
    }

    std::cout << "All DICOM pixel data tests passed.\n";
    return EXIT_SUCCESS;
}
