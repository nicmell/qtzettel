#pragma once

#include "csvformat.h"

#include <QByteArrayView>

// The format of a file from its bytes alone, by the section "Detection" of
// plans/csv/csv-in-qtzettel.md.
CsvFormat detectCsvFormat(QByteArrayView bytes);
