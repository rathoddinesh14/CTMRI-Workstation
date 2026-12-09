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
    const char* intercept = "0",
    bool includeSamplesPerPixel = true,
    bool includePhotometric = true
) {
    DcmFileFormat file;
    DcmDataset* dataset = file.getDataset();

    dataset->putAndInsertString(
        DCM_SOPClassUID,
        std::string(modality) == "MR" ? UID_MRImageStorage : UID_CTImageStorage);
    dataset->putAndInsertString(DCM_SOPInstanceUID, "1.2.3.4.1");
    dataset->putAndInsertString(DCM_StudyInstanceUID, "1.2.3.1");
    dataset->putAndInsertString(DCM_SeriesInstanceUID, "1.2.3.2");
    dataset->putAndInsertString(DCM_Modality, modality);
    dataset->putAndInsertUint16(DCM_Rows, 2);
    dataset->putAndInsertUint16(DCM_Columns, 2);
    if (includeSamplesPerPixel) {
        dataset->putAndInsertUint16(DCM_SamplesPerPixel, 1);
    }
    if (includePhotometric) {
        dataset->putAndInsertString(DCM_PhotometricInterpretation, "MONOCHROME2");
    }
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

bool writeEightBitDicom(
    const std::filesystem::path& path,
    const Uint8* bytes,
    unsigned long byteCount,
    Uint16 bitsStored,
    Uint16 highBit,
    Uint16 pixelRepresentation
) {
    DcmFileFormat file;
    DcmDataset* dataset = file.getDataset();

    dataset->putAndInsertString(DCM_SOPClassUID, UID_CTImageStorage);
    dataset->putAndInsertString(DCM_SOPInstanceUID, "1.2.3.5.1");
    dataset->putAndInsertString(DCM_StudyInstanceUID, "1.2.3.5.2");
    dataset->putAndInsertString(DCM_SeriesInstanceUID, "1.2.3.5.3");
    dataset->putAndInsertString(DCM_Modality, "CT");
    dataset->putAndInsertUint16(DCM_Rows, 2);
    dataset->putAndInsertUint16(DCM_Columns, 2);
    dataset->putAndInsertUint16(DCM_SamplesPerPixel, 1);
    dataset->putAndInsertString(DCM_PhotometricInterpretation, "MONOCHROME2");
    dataset->putAndInsertUint16(DCM_BitsAllocated, 8);
    dataset->putAndInsertUint16(DCM_BitsStored, bitsStored);
    dataset->putAndInsertUint16(DCM_HighBit, highBit);
    dataset->putAndInsertUint16(DCM_PixelRepresentation, pixelRepresentation);
    dataset->putAndInsertUint8Array(DCM_PixelData, bytes, byteCount);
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
        expect(result.pixelData.storedValues == expected,
               "unsigned 16-bit values should be preserved");
    }
}

void testReadsUnsignedEightBitPixels() {
    const Uint8 bytes[] = {0, 1, 127, 255};
    const auto path = fixture("unsigned8.dcm");
    expect(writeEightBitDicom(path, bytes, 4, 8, 7, 0),
           "unsigned 8-bit fixture should be written");

    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);
    expect(static_cast<bool>(result), "unsigned 8-bit image should decode");
    if (result) {
        const std::vector<std::int32_t> expected{0, 1, 127, 255};
        expect(result.pixelData.storedValues == expected,
               "unsigned 8-bit values should be preserved");
    }
}

void testReadsSignedEightBitPixels() {
    const Uint8 bytes[] = {0x00, 0x7F, 0x80, 0xFF};
    const auto path = fixture("signed8.dcm");
    expect(writeEightBitDicom(path, bytes, 4, 8, 7, 1),
           "signed 8-bit fixture should be written");

    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);
    expect(static_cast<bool>(result), "signed 8-bit image should decode");
    if (result) {
        const std::vector<std::int32_t> expected{0, 127, -128, -1};
        expect(result.pixelData.storedValues == expected,
               "signed 8-bit values should be sign-extended");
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
        const std::vector<std::int32_t> expectedStored{0, 2047, -2048, -1};
        const std::vector<double> expectedModality{
            -1024.0, 3070.0, -5120.0, -1026.0
        };
        expect(result.pixelData.storedValues == expectedStored,
               "12-bit signed samples should be sign-extended correctly");
        expect(result.pixelData.modalityValues.size() == 4,
               "four CT modality values should be returned");
        if (result.pixelData.modalityValues.size() == 4) {
            for (std::size_t i = 0; i < 4; ++i) {
                expect(std::abs(result.pixelData.modalityValues[i] -
                                expectedModality[i]) < 1.0e-9,
                       "CT rescale should apply slope and intercept");
            }
        }
    }
}

void testExtractsBitsUsingHighBitPosition() {
    // BitsStored=12 and HighBit=14 means the stored value occupies bits 3..14.
    const Uint16 words[] = {0x0000, 0x3FF8, 0x4000, 0x7FF8};
    const auto path = fixture("highbit_offset.dcm");
    expect(writeBaseDicom(path, 16, 12, 14, 1, words, 4),
           "non-default HighBit fixture should be written");

    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);
    expect(static_cast<bool>(result), "non-default HighBit image should decode");
    if (result) {
        const std::vector<std::int32_t> expected{0, 2047, -2048, -1};
        expect(result.pixelData.storedValues == expected,
               "sample bits should be shifted according to HighBit");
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

void testRejectsMissingSamplesPerPixel() {
    const Uint16 words[] = {0, 1, 2, 3};
    const auto path = fixture("missing_samples_per_pixel.dcm");
    expect(writeBaseDicom(
               path, 16, 16, 15, 0, words, 4, "CT", "1", "0", false, true),
           "missing SamplesPerPixel fixture should be written");

    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);
    expect(!static_cast<bool>(result),
           "missing SamplesPerPixel should be rejected");
    expect(result.error.find("SamplesPerPixel") != std::string::npos,
           "missing SamplesPerPixel should produce a specific error");
}

void testRejectsMissingPhotometricInterpretation() {
    const Uint16 words[] = {0, 1, 2, 3};
    const auto path = fixture("missing_photometric.dcm");
    expect(writeBaseDicom(
               path, 16, 16, 15, 0, words, 4, "CT", "1", "0", true, false),
           "missing PhotometricInterpretation fixture should be written");

    const ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);
    expect(!static_cast<bool>(result),
           "missing PhotometricInterpretation should be rejected");
    expect(result.error.find("PhotometricInterpretation") != std::string::npos,
           "missing PhotometricInterpretation should produce a specific error");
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
    testReadsUnsignedEightBitPixels();
    testReadsSignedEightBitPixels();
    testDecodesSignedTwelveBitPixelsAndCtRescale();
    testExtractsBitsUsingHighBitPosition();
    testDoesNotApplyCtRescaleToMri();
    testRejectsMissingSamplesPerPixel();
    testRejectsMissingPhotometricInterpretation();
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
