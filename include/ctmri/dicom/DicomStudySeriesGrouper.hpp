#pragma once

#include <ctmri/dicom/DicomMetadata.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace ctmri::dicom {

struct DicomInstance {
    std::filesystem::path filePath;
    DicomMetadata metadata;
};

struct DicomSeries {
    std::string seriesInstanceUid;
    std::string modality;
    std::vector<DicomInstance> instances;
};

struct DicomStudy {
    std::string studyInstanceUid;
    std::vector<DicomSeries> series;
};

struct DicomGroupingIssue {
    std::filesystem::path filePath;
    std::string message;
};

struct DicomGroupingResult {
    std::vector<DicomStudy> studies;
    std::vector<DicomGroupingIssue> issues;

    [[nodiscard]] bool hasIssues() const noexcept {
        return !issues.empty();
    }

    [[nodiscard]] std::size_t instanceCount() const noexcept {
        std::size_t count = 0;
        for (const auto& study : studies) {
            for (const auto& series : study.series) {
                count += series.instances.size();
            }
        }
        return count;
    }
};

/**
 * Reads DICOM metadata and groups instances by StudyInstanceUID and
 * SeriesInstanceUID. Invalid files, duplicate SOPInstanceUIDs and
 * inconsistent series geometry are reported in `issues` and are not
 * inserted into a series.
 *
 * This class performs metadata grouping only; it does not decode pixels,
 * resample images, or infer identity from filenames.
 */
class DicomStudySeriesGrouper {
public:
    [[nodiscard]] DicomGroupingResult group(
        const std::vector<std::filesystem::path>& filePaths
    ) const;
};

} // namespace ctmri::dicom
