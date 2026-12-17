#include "textfile.h"

#include <QChar>
#include <QStringDecoder>
#include <QStringEncoder>

#include <utility>

using namespace Qt::StringLiterals;

namespace {

// `text` in the encoding of `byteOrderMark`, after that mark. With no mark,
// UTF-8.
QByteArray encodedAs(QString text,
                     std::optional<QStringConverter::Encoding> byteOrderMark) {
  if (byteOrderMark) {
    text.prepend(QChar(QChar::ByteOrderMark));
  }
  QStringEncoder encoder(byteOrderMark.value_or(QStringConverter::Utf8));
  return encoder.encode(text);
}

QByteArray encoded(QStringView text, TextFile file) {
  QString lines = text.toString();
  if (file.lineEnding == LineEnding::CrLf) {
    lines.replace(u'\n', u"\r\n"_s);
  }
  return encodedAs(std::move(lines), file.byteOrderMark);
}

} // namespace

DecodedText decodeText(QByteArrayView bytes) {
  const std::optional<QStringConverter::Encoding> byteOrderMark =
      QStringConverter::encodingForData(bytes);
  QStringDecoder decoder(byteOrderMark.value_or(QStringConverter::Utf8),
                         QStringDecoder::Flag::Stateless);
  const QString raw = decoder.decode(bytes);
  const qsizetype newline = raw.indexOf(u'\n');
  const bool crlf = newline > 0 && raw.at(newline - 1) == u'\r';
  QString text = raw;
  text.replace(u"\r\n"_s, u"\n"_s);
  TextFile file{.lineEnding = crlf ? LineEnding::CrLf : LineEnding::Lf,
                .byteOrderMark = byteOrderMark,
                .lossless = true,
                .mixedLineEndings = false};
  // A save gives each line the ending of the first one.
  file.lossless = encoded(text, file) == bytes;
  file.mixedLineEndings =
      !file.lossless && encodedAs(raw, byteOrderMark) == bytes;
  return {.text = text, .file = file};
}

std::expected<QByteArray, QString> encodeText(QStringView text, TextFile file) {
  if (!file.lossless) {
    return std::unexpected(
        file.mixedLineEndings
            ? QCoreApplication::translate(
                  "TextFile",
                  "The file ends its lines in different ways, so it is "
                  "read-only")
            : QCoreApplication::translate(
                  "TextFile",
                  "The file is not valid text, so it is read-only"));
  }
  return encoded(text, file);
}
