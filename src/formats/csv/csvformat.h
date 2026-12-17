#pragma once

#include <QStringView>

enum class CsvEncoding {
  Utf8,
  Utf16Le,
  Utf16Be,
  Utf32Le,
  Utf32Be,
  Windows1252,
  Latin1,
};

enum class CsvSeparator {
  Comma,
  Semicolon,
  Tab,
  Pipe,
};

enum class CsvQuotes {
  // Two quotes stand for one.
  Doubled,
  // A backslash makes the next character literal.
  Backslash,
  None,
};

enum class CsvDecimal {
  Point,
  Comma,
};

enum class CsvHeader {
  Off,
  On,
};

// The format of a CSV file. The defaults are the format of a new table.
struct CsvFormat {
  CsvEncoding encoding = CsvEncoding::Utf8;
  CsvSeparator separator = CsvSeparator::Comma;
  CsvQuotes quotes = CsvQuotes::Doubled;
  CsvDecimal decimal = CsvDecimal::Point;
  CsvHeader header = CsvHeader::Off;

  friend bool operator==(const CsvFormat &, const CsvFormat &) = default;
};

constexpr char16_t separatorCharacter(CsvSeparator separator) {
  switch (separator) {
  case CsvSeparator::Comma:
    return u',';
  case CsvSeparator::Semicolon:
    return u';';
  case CsvSeparator::Tab:
    return u'\t';
  case CsvSeparator::Pipe:
    return u'|';
  }
  return u',';
}

// Windows-1252 and ISO-8859-1.
constexpr bool isSingleByte(CsvEncoding encoding) {
  return encoding == CsvEncoding::Windows1252 ||
         encoding == CsvEncoding::Latin1;
}

constexpr char16_t decimalCharacter(CsvDecimal decimal) {
  return decimal == CsvDecimal::Comma ? u',' : u'.';
}

// A number as the section "Detection" of plans/csv/csv-in-qtzettel.md defines
// it, with no locale.
bool isCsvNumber(QStringView value, CsvDecimal decimal);
