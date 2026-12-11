#include <ctmri/dicom/DicomMetadataReader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <dcmtk/dcmdata/dctk.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

class TemporaryDirectory {
public:
    TemporaryDirectory() {
        static std::atomic<unsigned long> sequence{0};
        const auto timestamp =
            std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() /
            ("ctmri_metadata_tests_" + std::to_string(timestamp) + "_" +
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

} // namespace

TEST_CASE("DICOM metadata reader reads required metadata", "[dicom][metadata]") {
    TemporaryDirectory temp;
    const auto path = temp.file("ctmri_metadata_valid.dcm");
    REQUIRE(writeValidDicom(path));

    ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);

    REQUIRE(result);
    CHECK(result.metadata.modality == "CT");
    CHECK(result.metadata.rows == 512);
    CHECK(result.metadata.columns == 256);
    CHECK(result.metadata.pixelSpacingMm[0] == 0.75);
    CHECK(result.metadata.pixelSpacingMm[1] == 0.80);
    CHECK(result.metadata.imagePositionPatient.has_value());
    CHECK(result.metadata.sopInstanceUid.has_value());
}

TEST_CASE("DICOM metadata reader accepts padded decimal values", "[dicom][metadata]") {
    TemporaryDirectory temp;
    const auto path = temp.file("ctmri_metadata_padded_decimals.dcm");
    REQUIRE(writeValidDicom(path, "0.75 \\ 0.80"));

    ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);

    REQUIRE(result);
    CHECK(result.metadata.pixelSpacingMm[0] == 0.75);
    CHECK(result.metadata.pixelSpacingMm[1] == 0.80);
}

TEST_CASE("DICOM metadata reader rejects malformed decimal values", "[dicom][metadata]") {
    TemporaryDirectory temp;
    const auto path = temp.file("ctmri_metadata_invalid_decimal.dcm");
    REQUIRE(writeValidDicom(path, "0.75\\invalid"));

    ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);

    REQUIRE_FALSE(result);
    CHECK(result.error.find("PixelSpacing") != std::string::npos);
}

TEST_CASE("DICOM metadata reader rejects invalid image orientation", "[dicom][metadata]") {
    TemporaryDirectory temp;
    ctmri::dicom::DicomMetadataReader reader;

    SECTION("non-unit direction cosine") {
        const auto path = temp.file("ctmri_metadata_non_unit_orientation.dcm");
        REQUIRE(writeValidDicom(path, "0.75\\0.80", "2\\0\\0\\0\\1\\0"));
        const auto result = reader.read(path);
        REQUIRE_FALSE(result);
        CHECK(result.error.find("ImageOrientationPatient") != std::string::npos);
    }

    SECTION("non-orthogonal direction cosines") {
        const auto path =
            temp.file("ctmri_metadata_non_orthogonal_orientation.dcm");
        REQUIRE(writeValidDicom(
            path, "0.75\\0.80", "1\\0\\0\\0.5\\0.5\\0"));
        const auto result = reader.read(path);
        REQUIRE_FALSE(result);
        CHECK(result.error.find("ImageOrientationPatient") != std::string::npos);
    }
}

TEST_CASE("DICOM metadata reader rejects missing file", "[dicom][metadata]") {
    TemporaryDirectory temp;
    ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(temp.file("ctmri_file_that_does_not_exist.dcm"));

    REQUIRE_FALSE(result);
    CHECK_FALSE(result.error.empty());
}

TEST_CASE("DICOM metadata reader rejects malformed file", "[dicom][metadata]") {
    TemporaryDirectory temp;
    const auto path = temp.file("ctmri_metadata_malformed.dcm");
    {
        std::ofstream output(path);
        REQUIRE(output);
        output << "this is not a DICOM file";
    }

    ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);

    REQUIRE_FALSE(result);
    CHECK(result.error.find(path.string()) != std::string::npos);
}

TEST_CASE("DICOM metadata reader rejects missing required tag", "[dicom][metadata]") {
    TemporaryDirectory temp;
    const auto path = temp.file("ctmri_metadata_missing_tag.dcm");
    DcmFileFormat file;
    DcmDataset* dataset = file.getDataset();
    dataset->putAndInsertString(DCM_StudyInstanceUID, "1.2.3");
    dataset->putAndInsertString(DCM_SeriesInstanceUID, "1.2.3.1");
    REQUIRE(file.saveFile(
        path.string().c_str(), EXS_LittleEndianExplicit).good());

    ctmri::dicom::DicomMetadataReader reader;
    const auto result = reader.read(path);

    REQUIRE_FALSE(result);
    CHECK(result.error.find("Modality") != std::string::npos);
}
