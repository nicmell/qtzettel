#pragma once

#include "csvformat.h"
#include "csvreader.h"
#include "csvtable.h"

#include <QList>
#include <QStringList>
#include <QStringView>

#include <expected>
#include <optional>

struct CsvReading {
  // The values of each record before the error.
  QList<QStringList> cells;
  std::optional<CsvError> error;
};

inline QStringList valuesOf(QStringView text, const CsvRecord &record,
                            CsvQuotes quotes) {
  QStringList values;
  values.reserve(record.fields.size());
  for (const CsvField &field : record.fields) {
    values.append(csvValue(text.sliced(field.start, field.length), quotes));
  }
  return values;
}

inline CsvReading readCsv(QStringView text, CsvSeparator separator,
                          CsvQuotes quotes) {
  CsvReading reading;
  CsvReader reader(text, separator, quotes);
  while (const std::optional<CsvRecord> record = reader.next()) {
    reading.cells.append(valuesOf(text, *record, quotes));
  }
  reading.error = reader.error();
  return reading;
}

// Makes the change that a command of `table` gave, and gives the change that
// undoes it.
inline std::expected<CsvChange, CsvRefusal>
made(CsvTable &table, const std::expected<CsvChange, CsvRefusal> &change) {
  return change.transform(
      [&table](const CsvChange &made) { return table.apply(made); });
}
