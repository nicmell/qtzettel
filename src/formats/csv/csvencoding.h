#pragma once

#include "csvformat.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QString>
#include <QStringView>

#include <expected>
#include <optional>

struct CsvText {
  // With no byte order mark.
  QString text;
  bool byteOrderMark = false;
  // False when the bytes are not valid in the encoding. U+FFFD stands for each
  // wrong sequence.
  bool valid = true;
};

// The encoding that the byte order mark at the start of `bytes` names.
std::optional<CsvEncoding> encodingOfByteOrderMark(QByteArrayView bytes);
// `bytes` in `encoding`, with the byte order mark of `encoding` cut.
CsvText decodeCsv(QByteArrayView bytes, CsvEncoding encoding);
// The first character of `text` that `encoding` cannot write. No encoding
// writes a surrogate with no pair.
std::optional<char32_t> unwritableCharacter(QStringView text,
                                            CsvEncoding encoding);
// `text` in `encoding`, after the byte order mark of `encoding` if
// `byteOrderMark`. Fails with unwritableCharacter().
std::expected<QByteArray, char32_t>
encodeCsv(QStringView text, CsvEncoding encoding, bool byteOrderMark);
// The name of `encoding` for the user.
QString csvEncodingName(CsvEncoding encoding);
