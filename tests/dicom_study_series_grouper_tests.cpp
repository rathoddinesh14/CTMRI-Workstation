#include <ctmri/dicom/DicomStudySeriesGrouper.hpp>

#include <catch2/catch_test_macros.hpp>
#include <dcmtk/dcmdata/dctk.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

class TemporaryDirectory {
public:
    TemporaryDirectory() {
        static std::atomic<unsigned long> sequence{0};
        const auto timestamp =
            std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
            ("ctmri_grouping_tests_" + std::to_string(timestamp) + "_" +
             std::to_string(sequence.fetch_add(1)));
        std::filesystem::create_directories(path_);
    }

    ~TemporaryDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    std::filesystem::path file(const std::string& name) const {
        return path_ / name;
    }

private:
    std::filesystem::path path_;
};

struct SyntheticDicom {
    std::string studyUid = "1.2.826.0.1.3680043.10.543.1";
    std::string seriesUid = "1.2.826.0.1.3680043.10.543.1.1";
    std::string sopUid = "1.2.826.0.1.3680043.10.543.1.1.1";
    std::string modality = "CT";
    Uint16 rows = 512;
    Uint16 columns = 256;
    std::string pixelSpacing = "0.75\\0.80";
    std::string orientation = "1\\0\\0\\0\\1\\0";
};

bool writeDicom(
    const std::filesystem::path& path,
    const SyntheticDicom& values = {}
) {
    DcmFileFormat file;
    DcmDataset* dataset = file.getDataset();

    dataset->putAndInsertString(DCM_SOPClassUID, UID_CTImageStorage);
    dataset->putAndInsertString(DCM_SOPInstanceUID, values.sopUid.c_str());
    dataset->putAndInsertString(DCM_StudyInstanceUID, values.studyUid.c_str());
    dataset->putAndInsertString(DCM_SeriesInstanceUID, values.seriesUid.c_str());
    dataset->putAndInsertString(DCM_Modality, values.modality.c_str());
    dataset->putAndInsertUint16(DCM_Rows, values.rows);
    dataset->putAndInsertUint16(DCM_Columns, values.columns);
    dataset->putAndInsertString(DCM_PixelSpacing, values.pixelSpacing.c_str());
    dataset->putAndInsertString(
        DCM_ImageOrientationPatient, values.orientation.c_str());
    dataset->putAndInsertString(DCM_ImagePositionPatient, "0\\0\\0");

    return file.saveFile(
        path.string().c_str(), EXS_LittleEndianExplicit).good();
}

} // namespace

TEST_CASE("DICOM grouping uses study and series UIDs, not filenames",
          "[dicom][grouping]") {
    TemporaryDirectory temp;
    auto first = SyntheticDicom{};
    auto second = first;
    second.sopUid += ".2";

    // Deliberately unrelated names and reverse lexical order.
    const auto pathA = temp.file("zebra.dcm");
    const auto pathB = temp.file("completely-unrelated-name.dcm");
    REQUIRE(writeDicom(pathA, first));
    REQUIRE(writeDicom(pathB, second));

    const auto result =
        ctmri::dicom::DicomStudySeriesGrouper{}.group({pathA, pathB});

    REQUIRE_FALSE(result.hasIssues());
    REQUIRE(result.studies.size() == 1);
    REQUIRE(result.studies[0].series.size() == 1);
    CHECK(result.studies[0].studyInstanceUid == first.studyUid);
    CHECK(result.studies[0].series[0].seriesInstanceUid == first.seriesUid);
    CHECK(result.studies[0].series[0].instances.size() == 2);
    CHECK(result.instanceCount() == 2);
}

TEST_CASE("DICOM grouping separates multiple studies and series",
          "[dicom][grouping]") {
    TemporaryDirectory temp;
    auto a = SyntheticDicom{};
    auto b = a;
    b.sopUid += ".2";
    b.seriesUid += ".2";
    auto c = a;
    c.sopUid += ".3";
    c.studyUid += ".2";
    c.seriesUid += ".2";

    const auto p1 = temp.file("one.dcm");
    const auto p2 = temp.file("two.dcm");
    const auto p3 = temp.file("three.dcm");
    REQUIRE(writeDicom(p1, a));
    REQUIRE(writeDicom(p2, b));
    REQUIRE(writeDicom(p3, c));

    const auto result =
        ctmri::dicom::DicomStudySeriesGrouper{}.group({p1, p2, p3});

    REQUIRE_FALSE(result.hasIssues());
    REQUIRE(result.studies.size() == 2);
    CHECK(result.studies[0].series.size() == 2);
    CHECK(result.studies[1].series.size() == 1);
    CHECK(result.instanceCount() == 3);
}

TEST_CASE("DICOM grouping rejects duplicate SOP Instance UIDs",
          "[dicom][grouping]") {
    TemporaryDirectory temp;
    const auto first = temp.file("first.dcm");
    const auto duplicate = temp.file("duplicate.dcm");
    auto values = SyntheticDicom{};
    REQUIRE(writeDicom(first, values));
    values.seriesUid += ".another-series";
    REQUIRE(writeDicom(duplicate, values));

    const auto result =
        ctmri::dicom::DicomStudySeriesGrouper{}.group({first, duplicate});

    REQUIRE(result.instanceCount() == 1);
    REQUIRE(result.issues.size() == 1);
    CHECK(result.issues[0].message.find("Duplicate SOPInstanceUID") !=
          std::string::npos);
}

TEST_CASE("DICOM grouping rejects inconsistent dimensions",
          "[dicom][grouping]") {
    TemporaryDirectory temp;
    auto firstValues = SyntheticDicom{};
    auto secondValues = firstValues;
    secondValues.sopUid += ".2";
    secondValues.rows = 256;

    const auto first = temp.file("valid.dcm");
    const auto second = temp.file("wrong-dimensions.dcm");
    REQUIRE(writeDicom(first, firstValues));
    REQUIRE(writeDicom(second, secondValues));

    const auto result =
        ctmri::dicom::DicomStudySeriesGrouper{}.group({first, second});

    REQUIRE(result.instanceCount() == 1);
    REQUIRE(result.issues.size() == 1);
    CHECK(result.issues[0].message.find("Inconsistent Rows") !=
          std::string::npos);
}

TEST_CASE("DICOM grouping rejects inconsistent pixel spacing and orientation",
          "[dicom][grouping]") {
    TemporaryDirectory temp;
    auto base = SyntheticDicom{};
    auto spacingMismatch = base;
    spacingMismatch.sopUid += ".2";
    spacingMismatch.pixelSpacing = "0.90\\0.80";
    auto orientationMismatch = base;
    orientationMismatch.sopUid += ".3";
    orientationMismatch.orientation = "0\\1\\0\\-1\\0\\0";

    const auto p1 = temp.file("base.dcm");
    const auto p2 = temp.file("spacing.dcm");
    const auto p3 = temp.file("orientation.dcm");
    REQUIRE(writeDicom(p1, base));
    REQUIRE(writeDicom(p2, spacingMismatch));
    REQUIRE(writeDicom(p3, orientationMismatch));

    const auto result =
        ctmri::dicom::DicomStudySeriesGrouper{}.group({p1, p2, p3});

    CHECK(result.instanceCount() == 1);
    CHECK(result.issues.size() == 2);
}

TEST_CASE("DICOM grouping reports unreadable files and continues",
          "[dicom][grouping]") {
    TemporaryDirectory temp;
    const auto valid = temp.file("valid.dcm");
    const auto invalid = temp.file("not-dicom.dcm");
    REQUIRE(writeDicom(valid));
    {
        std::ofstream output(invalid);
        REQUIRE(output.good());
        output << "not a DICOM dataset";
    }

    const auto result =
        ctmri::dicom::DicomStudySeriesGrouper{}.group({invalid, valid});

    CHECK(result.instanceCount() == 1);
    REQUIRE(result.issues.size() == 1);
    CHECK(result.issues[0].filePath == invalid);
}


TEST_CASE("DICOM grouping rejects inconsistent modality in a series",
          "[dicom][grouping]") {
    TemporaryDirectory temp;
    auto ct = SyntheticDicom{};
    auto mr = ct;
    mr.sopUid += ".2";
    mr.modality = "MR";

    const auto first = temp.file("ct-instance.dcm");
    const auto second = temp.file("mr-instance.dcm");
    REQUIRE(writeDicom(first, ct));
    REQUIRE(writeDicom(second, mr));

    const auto result =
        ctmri::dicom::DicomStudySeriesGrouper{}.group({first, second});

    CHECK(result.instanceCount() == 1);
    REQUIRE(result.issues.size() == 1);
    CHECK(result.issues[0].message.find("Inconsistent Modality") !=
          std::string::npos);
}
