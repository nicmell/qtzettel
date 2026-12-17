#pragma once

#include "documentformat.h"

#include <QByteArray>

#include <optional>

// The merge of the versions of a CSV file of two devices, by the section
// "Merge of two devices" of plans/csv/csv-in-qtzettel.md. None: keep both
// files.
std::optional<QByteArray> mergeCsvFiles(const FileVersions &versions);
