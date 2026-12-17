#include "csvencoding.h"

#include <QChar>
#include <QCoreApplication>
#include <QStringConverter>
#include <QStringDecoder>
#include <QStringEncoder>

#include <array>
#include <cstddef>
#include <string_view>

using namespace Qt::StringLiterals;
using namespace std::string_view_literals;

namespace {

struct ByteOrderMark {
  std::string_view bytes;
  CsvEncoding encoding;
};

// UTF-32 LE comes before UTF-16 LE, whose mark starts its own.
constexpr std::array<ByteOrderMark, 5> byteOrderMarks = {{
    {.bytes = "\xFF\xFE\0\0"sv, .encoding = CsvEncoding::Utf32Le},
    {.bytes = "\0\0\xFE\xFF"sv, .encoding = CsvEncoding::Utf32Be},
    {.bytes = "\xEF\xBB\xBF"sv, .encoding = CsvEncoding::Utf8},
    {.bytes = "\xFF\xFE"sv, .encoding = CsvEncoding::Utf16Le},
    {.bytes = "\xFE\xFF"sv, .encoding = CsvEncoding::Utf16Be},
}};

// The characters of Windows-1252 at the bytes 80 to 9F, with 0 for the bytes
// that have none. The other bytes are the ones of ISO-8859-1.
constexpr std::array<char16_t, 32> windows1252At80 = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
    0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178,
};

constexpr unsigned char tableStart = 0x80;
constexpr char32_t tableEnd = tableStart + windows1252At80.size();
constexpr char32_t lastLatin1 = 0xFF;

QByteArrayView byteOrderMarkOf(CsvEncoding encoding) {
  for (const ByteOrderMark &mark : byteOrderMarks) {
    if (mark.encoding == encoding) {
      return {mark.bytes.data(), static_cast<qsizetype>(mark.bytes.size())};
    }
  }
  return {};
}

QStringConverter::Encoding unicodeEncoding(CsvEncoding encoding) {
  switch (encoding) {
  case CsvEncoding::Utf16Le:
    return QStringConverter::Utf16LE;
  case CsvEncoding::Utf16Be:
    return QStringConverter::Utf16BE;
  case CsvEncoding::Utf32Le:
    return QStringConverter::Utf32LE;
  case CsvEncoding::Utf32Be:
    return QStringConverter::Utf32BE;
  default:
    return QStringConverter::Utf8;
  }
}

void decodeWindows1252(QByteArrayView bytes, CsvText &result) {
  result.text.reserve(bytes.size());
  for (const char byte : bytes) {
    const auto code = static_cast<unsigned char>(byte);
    char16_t character = code;
    const auto tableIndex = static_cast<std::size_t>(code - tableStart);
    if (code >= tableStart && tableIndex < windows1252At80.size()) {
      character = windows1252At80.at(tableIndex);
      if (character == 0) {
        result.valid = false;
        character = QChar::ReplacementCharacter;
      }
    }
    result.text.append(QChar(character));
  }
}

// A character of a text, with the number of UTF-16 units that it takes.
struct CodePoint {
  char32_t value = 0;
  qsizetype size = 1;
};

// A surrogate with no pair is a code point of its own.
CodePoint codePointAt(QStringView text, qsizetype index) {
  const QChar unit = text[index];
  if (unit.isHighSurrogate() && index + 1 < text.size() &&
      text[index + 1].isLowSurrogate()) {
    return {.value = QChar::surrogateToUcs4(unit, text[index + 1]), .size = 2};
  }
  return {.value = unit.unicode(), .size = 1};
}

std::optional<char> latin1Byte(char32_t character) {
  if (character > lastLatin1) {
    return std::nullopt;
  }
  return static_cast<char>(character);
}

std::optional<char> windows1252Byte(char32_t character) {
  if (character < tableStart ||
      (character >= tableEnd && character <= lastLatin1)) {
    return static_cast<char>(character);
  }
  for (std::size_t index = 0; index < windows1252At80.size(); ++index) {
    if (static_cast<char32_t>(windows1252At80.at(index)) == character) {
      return static_cast<char>(tableStart + index);
    }
  }
  return std::nullopt;
}

std::optional<char> singleByte(char32_t character, CsvEncoding encoding) {
  return encoding == CsvEncoding::Latin1 ? latin1Byte(character)
                                         : windows1252Byte(character);
}

bool isWritable(char32_t character, CsvEncoding encoding) {
  if (isSingleByte(encoding)) {
    return singleByte(character, encoding).has_value();
  }
  return !QChar::isSurrogate(character);
}

// Appends `text` in Windows-1252 or ISO-8859-1 to `bytes`, up to the first
// character that `encoding` cannot write, and gives that character.
std::optional<char32_t>
appendSingleBytes(QStringView text, CsvEncoding encoding, QByteArray &bytes) {
  bytes.reserve(bytes.size() + text.size());
  for (qsizetype index = 0; index < text.size();) {
    const CodePoint point = codePointAt(text, index);
    const std::optional<char> byte = singleByte(point.value, encoding);
    if (!byte) {
      return point.value;
    }
    bytes.append(*byte);
    index += point.size;
  }
  return std::nullopt;
}

// Appends `text` in a Unicode encoding to `bytes`, or gives its first
// surrogate with no pair.
std::optional<char32_t> appendUnicode(QStringView text, CsvEncoding encoding,
                                      QByteArray &bytes) {
  if (const std::optional<char32_t> character =
          unwritableCharacter(text, encoding)) {
    return character;
  }
  QStringEncoder encoder(unicodeEncoding(encoding),
                         QStringConverter::Flag::Stateless);
  const QByteArray encoded = encoder.encode(text);
  bytes.append(encoded);
  return std::nullopt;
}

} // namespace

std::optional<CsvEncoding> encodingOfByteOrderMark(QByteArrayView bytes) {
  for (const ByteOrderMark &mark : byteOrderMarks) {
    if (bytes.startsWith(QByteArrayView(
            mark.bytes.data(), static_cast<qsizetype>(mark.bytes.size())))) {
      return mark.encoding;
    }
  }
  return std::nullopt;
}

CsvText decodeCsv(QByteArrayView bytes, CsvEncoding encoding) {
  CsvText result;
  const QByteArrayView mark = byteOrderMarkOf(encoding);
  if (!mark.isEmpty() && bytes.startsWith(mark)) {
    bytes = bytes.sliced(mark.size());
    result.byteOrderMark = true;
  }
  switch (encoding) {
  case CsvEncoding::Windows1252:
    decodeWindows1252(bytes, result);
    break;
  case CsvEncoding::Latin1:
    result.text = QString::fromLatin1(bytes);
    break;
  default: {
    // The mark is cut already, so a second one stays in the text.
    QStringDecoder decoder(unicodeEncoding(encoding),
                           QStringConverter::Flag::Stateless |
                               QStringConverter::Flag::ConvertInitialBom);
    result.text = decoder.decode(bytes);
    result.valid = !decoder.hasError();
    break;
  }
  }
  return result;
}

std::optional<char32_t> unwritableCharacter(QStringView text,
                                            CsvEncoding encoding) {
  for (qsizetype index = 0; index < text.size();) {
    const CodePoint point = codePointAt(text, index);
    if (!isWritable(point.value, encoding)) {
      return point.value;
    }
    index += point.size;
  }
  return std::nullopt;
}

std::expected<QByteArray, char32_t>
encodeCsv(QStringView text, CsvEncoding encoding, bool byteOrderMark) {
  QByteArray bytes =
      byteOrderMark ? byteOrderMarkOf(encoding).toByteArray() : QByteArray();
  const std::optional<char32_t> unwritable =
      isSingleByte(encoding) ? appendSingleBytes(text, encoding, bytes)
                             : appendUnicode(text, encoding, bytes);
  if (unwritable) {
    return std::unexpected(*unwritable);
  }
  return bytes;
}

QString csvEncodingName(CsvEncoding encoding) {
  switch (encoding) {
  case CsvEncoding::Utf8:
    return u"UTF-8"_s;
  case CsvEncoding::Utf16Le:
    return u"UTF-16 LE"_s;
  case CsvEncoding::Utf16Be:
    return u"UTF-16 BE"_s;
  case CsvEncoding::Utf32Le:
    return u"UTF-32 LE"_s;
  case CsvEncoding::Utf32Be:
    return u"UTF-32 BE"_s;
  case CsvEncoding::Windows1252:
    return QCoreApplication::translate("CsvEncoding", "Western (Windows 1252)");
  case CsvEncoding::Latin1:
    return QCoreApplication::translate("CsvEncoding", "Western (ISO 8859-1)");
  }
  return {};
}
