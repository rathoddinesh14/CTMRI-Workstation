#include <ctmri/dicom/DicomPixelDataReader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <dcmtk/dcmdata/dctk.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

namespace {

class TemporaryDirectory {
public:
    TemporaryDirectory() {
        static std::atomic<unsigned long> sequence{0};
        const auto timestamp =
            std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() /
            ("ctmri_pixel_tests_" + std::to_string(timestamp) + "_" +
             std::to_string(sequence.fetch_add(1)));
        std::filesystem::create_directories(path);
    }

    ~TemporaryDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }

    std::filesystem::path file(const char* name) const {
        return path / name;
    }

private:
    std::filesystem::path path;
};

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

} // namespace

TEST_CASE("DICOM pixel reader decodes unsigned 16-bit pixels", "[dicom][pixel]") {
    TemporaryDirectory temp;
    const Uint16 words[] = {0, 100, 200, 65535};
    const auto path = temp.file("unsigned16.dcm");
    REQUIRE(writeBaseDicom(path, 16, 16, 15, 0, words, 4));

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE(result);
    CHECK(result.pixelData.rows == 2);
    CHECK(result.pixelData.columns == 2);
    CHECK(result.pixelData.storedValues ==
          std::vector<std::int32_t>{0, 100, 200, 65535});
}

TEST_CASE("DICOM pixel reader decodes unsigned 8-bit pixels", "[dicom][pixel]") {
    TemporaryDirectory temp;
    const Uint8 bytes[] = {0, 1, 127, 255};
    const auto path = temp.file("unsigned8.dcm");
    REQUIRE(writeEightBitDicom(path, bytes, 4, 8, 7, 0));

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE(result);
    CHECK(result.pixelData.storedValues ==
          std::vector<std::int32_t>{0, 1, 127, 255});
}

TEST_CASE("DICOM pixel reader decodes signed 8-bit pixels", "[dicom][pixel]") {
    TemporaryDirectory temp;
    const Uint8 bytes[] = {0x00, 0x7F, 0x80, 0xFF};
    const auto path = temp.file("signed8.dcm");
    REQUIRE(writeEightBitDicom(path, bytes, 4, 8, 7, 1));

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE(result);
    CHECK(result.pixelData.storedValues ==
          std::vector<std::int32_t>{0, 127, -128, -1});
}

TEST_CASE("DICOM pixel reader decodes signed 12-bit CT pixels and rescale", "[dicom][pixel][ct]") {
    TemporaryDirectory temp;
    const Uint16 words[] = {0x0000, 0x07FF, 0x0800, 0x0FFF};
    const auto path = temp.file("signed12_ct.dcm");
    REQUIRE(writeBaseDicom(
        path, 16, 12, 11, 1, words, 4, "CT", "2", "-1024"));

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE(result);
    CHECK(result.pixelData.storedValues ==
          std::vector<std::int32_t>{0, 2047, -2048, -1});
    REQUIRE(result.pixelData.modalityValues.size() == 4);
    const std::vector<double> expected{-1024.0, 3070.0, -5120.0, -1026.0};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(std::abs(result.pixelData.modalityValues[i] - expected[i]) <
              1.0e-9);
    }
}

TEST_CASE("DICOM pixel reader extracts samples with non-default HighBit", "[dicom][pixel]") {
    TemporaryDirectory temp;
    const Uint16 words[] = {0x0000, 0x3FF8, 0x4000, 0x7FF8};
    const auto path = temp.file("highbit_offset.dcm");
    REQUIRE(writeBaseDicom(path, 16, 12, 14, 1, words, 4));

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE(result);
    CHECK(result.pixelData.storedValues ==
          std::vector<std::int32_t>{0, 2047, -2048, -1});
}

TEST_CASE("DICOM pixel reader preserves MRI stored intensity", "[dicom][pixel][mr]") {
    TemporaryDirectory temp;
    const Uint16 words[] = {0, 10, 20, 30};
    const auto path = temp.file("mri_identity.dcm");
    REQUIRE(writeBaseDicom(
        path, 16, 16, 15, 0, words, 4, "MR", "3", "-100"));

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE(result);
    CHECK(result.pixelData.modalityValues ==
          std::vector<double>{0.0, 10.0, 20.0, 30.0});
}

TEST_CASE("DICOM pixel reader rejects missing SamplesPerPixel", "[dicom][pixel]") {
    TemporaryDirectory temp;
    const Uint16 words[] = {0, 1, 2, 3};
    const auto path = temp.file("missing_samples_per_pixel.dcm");
    REQUIRE(writeBaseDicom(
        path, 16, 16, 15, 0, words, 4, "CT", "1", "0", false, true));

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE_FALSE(result);
    CHECK(result.error.find("SamplesPerPixel") != std::string::npos);
}

TEST_CASE("DICOM pixel reader rejects missing PhotometricInterpretation", "[dicom][pixel]") {
    TemporaryDirectory temp;
    const Uint16 words[] = {0, 1, 2, 3};
    const auto path = temp.file("missing_photometric.dcm");
    REQUIRE(writeBaseDicom(
        path, 16, 16, 15, 0, words, 4, "CT", "1", "0", true, false));

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE_FALSE(result);
    CHECK(result.error.find("PhotometricInterpretation") != std::string::npos);
}

TEST_CASE("DICOM pixel reader rejects missing Modality", "[dicom][pixel]") {
    TemporaryDirectory temp;
    const auto path = temp.file("missing_modality.dcm");
    const Uint16 words[] = {0, 1, 2, 3};

    DcmFileFormat file;
    DcmDataset* dataset = file.getDataset();
    dataset->putAndInsertUint16(DCM_Rows, 2);
    dataset->putAndInsertUint16(DCM_Columns, 2);
    dataset->putAndInsertUint16(DCM_SamplesPerPixel, 1);
    dataset->putAndInsertString(DCM_PhotometricInterpretation, "MONOCHROME2");
    dataset->putAndInsertUint16(DCM_BitsAllocated, 16);
    dataset->putAndInsertUint16(DCM_BitsStored, 16);
    dataset->putAndInsertUint16(DCM_HighBit, 15);
    dataset->putAndInsertUint16(DCM_PixelRepresentation, 0);
    dataset->putAndInsertUint16Array(DCM_PixelData, words, 4);
    REQUIRE(file.saveFile(
        path.string().c_str(), EXS_LittleEndianExplicit).good());

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE_FALSE(result);
    CHECK(result.error.find("Modality") != std::string::npos);
}

TEST_CASE("DICOM pixel reader rejects unsupported BitsAllocated", "[dicom][pixel]") {
    TemporaryDirectory temp;
    const Uint16 words[] = {0, 1, 2, 3};
    const auto path = temp.file("unsupported_bits.dcm");
    REQUIRE(writeBaseDicom(path, 32, 16, 15, 0, words, 4));

    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(path);

    REQUIRE_FALSE(result);
    CHECK(result.error.find("8-bit and 16-bit") != std::string::npos);
}

TEST_CASE("DICOM pixel reader rejects missing file", "[dicom][pixel]") {
    TemporaryDirectory temp;
    ctmri::dicom::DicomPixelDataReader reader;
    const auto result = reader.read(temp.file("missing.dcm"));

    REQUIRE_FALSE(result);
    CHECK_FALSE(result.error.empty());
}
