#include <ctmri/dicom/DicomStudySeriesGrouper.hpp>

#include <ctmri/dicom/DicomMetadataReader.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <unordered_set>

namespace ctmri::dicom {
namespace {

constexpr double kGeometryTolerance = 1.0e-4;

bool nearlyEqual(double lhs, double rhs) {
    return std::abs(lhs - rhs) <=
           kGeometryTolerance * std::max({1.0, std::abs(lhs), std::abs(rhs)});
}

bool sameGeometry(const DicomMetadata& lhs, const DicomMetadata& rhs) {
    if (lhs.rows != rhs.rows || lhs.columns != rhs.columns) {
        return false;
    }

    for (std::size_t i = 0; i < lhs.pixelSpacingMm.size(); ++i) {
        if (!nearlyEqual(lhs.pixelSpacingMm[i], rhs.pixelSpacingMm[i])) {
            return false;
        }
    }

    for (std::size_t i = 0; i < lhs.imageOrientationPatient.size(); ++i) {
        if (!nearlyEqual(
                lhs.imageOrientationPatient[i],
                rhs.imageOrientationPatient[i])) {
            return false;
        }
    }

    return true;
}

DicomStudy* findStudy(
    std::vector<DicomStudy>& studies,
    const std::string& uid
) {
    const auto found = std::find_if(
        studies.begin(), studies.end(),
        [&uid](const DicomStudy& study) {
            return study.studyInstanceUid == uid;
        });
    return found == studies.end() ? nullptr : &*found;
}

DicomSeries* findSeries(
    DicomStudy& study,
    const std::string& uid
) {
    const auto found = std::find_if(
        study.series.begin(), study.series.end(),
        [&uid](const DicomSeries& series) {
            return series.seriesInstanceUid == uid;
        });
    return found == study.series.end() ? nullptr : &*found;
}

} // namespace

DicomGroupingResult DicomStudySeriesGrouper::group(
    const std::vector<std::filesystem::path>& filePaths
) const {
    DicomGroupingResult result;
    DicomMetadataReader reader;

    // SOP Instance UID is globally unique in DICOM, not merely unique inside
    // one series.
    std::unordered_set<std::string> acceptedSopInstanceUids;

    for (const auto& path : filePaths) {
        const auto readResult = reader.read(path);
        if (!readResult) {
            result.issues.push_back({path, readResult.error});
            continue;
        }

        const DicomMetadata& metadata = readResult.metadata;
        if (!metadata.sopInstanceUid || metadata.sopInstanceUid->empty()) {
            result.issues.push_back({
                path,
                "Missing required SOPInstanceUID; instance cannot be uniquely identified."
            });
            continue;
        }

        if (acceptedSopInstanceUids.contains(*metadata.sopInstanceUid)) {
            result.issues.push_back({
                path,
                "Duplicate SOPInstanceUID '" + *metadata.sopInstanceUid +
                    "'; duplicate instance was not added."
            });
            continue;
        }

        DicomStudy* study = findStudy(result.studies, metadata.studyInstanceUid);
        if (study == nullptr) {
            result.studies.push_back({metadata.studyInstanceUid, {}});
            study = &result.studies.back();
        }

        DicomSeries* series = findSeries(*study, metadata.seriesInstanceUid);
        if (series == nullptr) {
            study->series.push_back({
                metadata.seriesInstanceUid,
                metadata.modality,
                {}
            });
            series = &study->series.back();
        } else {
            const DicomMetadata& reference = series->instances.front().metadata;
            if (series->modality != metadata.modality) {
                result.issues.push_back({
                    path,
                    "Inconsistent Modality in SeriesInstanceUID '" +
                        metadata.seriesInstanceUid + "'."
                });
                continue;
            }
            if (!sameGeometry(reference, metadata)) {
                result.issues.push_back({
                    path,
                    "Inconsistent Rows, Columns, PixelSpacing, or "
                    "ImageOrientationPatient in SeriesInstanceUID '" +
                        metadata.seriesInstanceUid + "'."
                });
                continue;
            }
        }

        acceptedSopInstanceUids.insert(*metadata.sopInstanceUid);
        series->instances.push_back({path, metadata});
    }

    return result;
}

} // namespace ctmri::dicom
