# CTMRI-Workstation

C++20 foundation for a CT and MRI visualization workstation.

## Prerequisites

- CMake 3.20 or newer
- A C++ compiler with C++20 support
- Git

## DICOM metadata reader integration

## Dependency

Install DCMTK development headers and libraries.

Ubuntu/Debian:

```bash
sudo apt update
sudo apt install libdcmtk-dev
```

The project uses CMake's `FindDCMTK` support and links the DICOM reader to
`DCMTK::DCMTK`. The CMake integration snippets are in `cmake/`.

## API

```cpp
#include <ctmri/dicom/DicomMetadataReader.hpp>

ctmri::dicom::DicomMetadataReader reader;
const auto result = reader.read("/data/ct-study/instance.dcm");

if (!result) {
    // Log or display result.error.
    std::cerr << result.error << '\n';
    return;
}

const auto& metadata = result.metadata;
// metadata.studyInstanceUid
// metadata.seriesInstanceUid
// metadata.modality
// metadata.rows / metadata.columns
// metadata.pixelSpacingMm
// metadata.imageOrientationPatient
```

`DicomMetadataReader` reads metadata only; pixel decoding and volume assembly
belong to later ingestion stages. `PixelSpacing` is represented in DICOM's
row-then-column order. `ImageOrientationPatient` preserves the six values in
the order defined by the DICOM attribute.

## Build and test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Scope and limitations

- Reads one DICOM instance per call.
- Requires StudyInstanceUID, SeriesInstanceUID, Modality, Rows, Columns,
  PixelSpacing, and ImageOrientationPatient.
- ImagePositionPatient and descriptive fields are optional.
- Does not decode pixel data, inspect private tags, group series, or resample
  images.
- Does not expose patient name or other direct patient identifiers.
