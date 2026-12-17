#pragma once

#include "csvformat.h"

#include <QByteArrayView>
#include <QString>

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
