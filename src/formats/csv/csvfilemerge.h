#pragma once

#include "documentformat.h"

#include <QByteArray>

#include <optional>

// The largest version of a CSV file that mergeCsvFiles() merges.
inline constexpr qsizetype largestMergedFile = qsizetype{16} * 1024 * 1024;

// The merge of the versions of a CSV file of two devices, by the section
// "Merge of two devices" of plans/csv/csv-in-qtzettel.md. None: keep both
// files.
std::optional<QByteArray> mergeCsvFiles(const FileVersions &versions);
