#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QCoreApplication>
#include <QString>
#include <QStringConverter>
#include <QStringView>

#include <expected>
#include <optional>

enum class LineEnding {
  Lf,
  CrLf,
};

// What an encode of a text keeps from the decode of its bytes.
struct TextFile {
  // The ending of the first line, which an encode gives to each line.
  LineEnding lineEnding = LineEnding::Lf;
  // The encoding that the byte order mark at the start of the file names. A
  // file with no mark is UTF-8.
  std::optional<QStringConverter::Encoding> byteOrderMark = std::nullopt;
  // Q-36: false when an encode of the text does not give back the bytes, as
  // for a file that is not valid UTF-8, or one whose lines end in different
  // ways. Such a file opens read-only.
  bool lossless = true;
  // True when only the endings of some lines keep an encode from giving back
  // the bytes.
  bool mixedLineEndings = false;
};

struct DecodedText {
  // With LF line endings and no byte order mark. A CR that ends no line stays.
  QString text;
  TextFile file;
};

DecodedText decodeText(QByteArrayView bytes);
// `text`, with the line endings of DecodedText::text, in the encoding and
// with the line endings of `file`. Refuses a file that is not lossless.
std::expected<QByteArray, QString> encodeText(QStringView text, TextFile file);
