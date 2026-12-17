#pragma once

#include "csvformat.h"

#include <QList>
#include <QString>
#include <QStringView>

#include <optional>

// A field of a decoded file, with its quotes, as a place in the text.
struct CsvField {
  qsizetype start = 0;
  qsizetype length = 0;
};

struct CsvError {
  // The errors E1, E2 and E3 of the contract.
  enum class Kind { Encoding, OpenQuote, StrayQuote };
  Kind kind = Kind::Encoding;
  // From 1, with the header as record 1. 0 for Kind::Encoding.
  qsizetype record = 0;
  // From 1. 0 for Kind::Encoding.
  qsizetype field = 0;
};

// A record of a decoded file, as a place in the text.
struct CsvRecord {
  qsizetype start = 0;
  // With no line end.
  qsizetype length = 0;
  // 0 at the end of a file with no last line end, 2 for CR LF.
  qsizetype lineEndLength = 0;
  QList<CsvField> fields;
};

// Reads the records of a decoded file in order, and copies no text.
class CsvReader {
public:
  CsvReader(QStringView text, CsvSeparator separator, CsvQuotes quotes);

  // None at the end of the text and at an error.
  std::optional<CsvRecord> next();
  [[nodiscard]] std::optional<CsvError> error() const { return m_error; }
  // The place after the last record, or of the error.
  [[nodiscard]] qsizetype position() const { return m_position; }

private:
  std::optional<CsvField> readField(qsizetype fieldNumber);
  std::optional<CsvError::Kind> skipPlainField();
  std::optional<CsvError::Kind> skipQuotedField();
  [[nodiscard]] bool endsField(qsizetype position) const;
  [[nodiscard]] qsizetype lineEndLengthAt(qsizetype position) const;

  QStringView m_text;
  char16_t m_separator;
  CsvQuotes m_quotes;
  qsizetype m_position = 0;
  qsizetype m_record = 0;
  bool m_finished = false;
  std::optional<CsvError> m_error;
};

// The value of a field that CsvReader gave.
QString csvValue(QStringView field, CsvQuotes quotes);
