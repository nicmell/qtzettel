#include "csvdetector.h"

#include "csvencoding.h"
#include "csvreader.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <array>
#include <utility>

namespace {

struct Candidate {
  CsvSeparator separator;
  CsvQuotes quotes;
  CsvDecimal decimal;
};

// In the order of the contract: with equal scores, the first one wins.
constexpr std::array<Candidate, 11> candidates = {{
    {.separator = CsvSeparator::Comma,
     .quotes = CsvQuotes::Doubled,
     .decimal = CsvDecimal::Point},
    {.separator = CsvSeparator::Comma,
     .quotes = CsvQuotes::Backslash,
     .decimal = CsvDecimal::Point},
    {.separator = CsvSeparator::Comma,
     .quotes = CsvQuotes::None,
     .decimal = CsvDecimal::Point},
    {.separator = CsvSeparator::Semicolon,
     .quotes = CsvQuotes::Doubled,
     .decimal = CsvDecimal::Comma},
    {.separator = CsvSeparator::Semicolon,
     .quotes = CsvQuotes::Backslash,
     .decimal = CsvDecimal::Comma},
    {.separator = CsvSeparator::Semicolon,
     .quotes = CsvQuotes::None,
     .decimal = CsvDecimal::Comma},
    {.separator = CsvSeparator::Tab,
     .quotes = CsvQuotes::Doubled,
     .decimal = CsvDecimal::Point},
    {.separator = CsvSeparator::Tab,
     .quotes = CsvQuotes::None,
     .decimal = CsvDecimal::Point},
    {.separator = CsvSeparator::Tab,
     .quotes = CsvQuotes::Doubled,
     .decimal = CsvDecimal::Comma},
    {.separator = CsvSeparator::Tab,
     .quotes = CsvQuotes::None,
     .decimal = CsvDecimal::Comma},
    {.separator = CsvSeparator::Comma,
     .quotes = CsvQuotes::Doubled,
     .decimal = CsvDecimal::Comma},
}};

constexpr qsizetype scoredRecords = 5;
constexpr qsizetype scoredCharacters = 1'048'576;
// No encoding of the contract takes more bytes for one UTF-16 unit, and a
// byte order mark takes 4 at most.
constexpr qsizetype scoredBytes = (4 * scoredCharacters) + 4;
constexpr qsizetype allEqualPoints = 5;
constexpr qsizetype numberPointsLimit = 5;

// The first records of a text, which give the score of a candidate.
struct Reading {
  bool failed = false;
  QList<qsizetype> fieldCounts;
  QStringList firstValues;
  qsizetype numbers = 0;
};

// The start of a file, which the candidates read.
struct Sample {
  QString text;
  bool cut = false;
};

CsvEncoding detectEncoding(QByteArrayView bytes) {
  if (const std::optional<CsvEncoding> marked =
          encodingOfByteOrderMark(bytes)) {
    return *marked;
  }
  if (bytes.isValidUtf8()) {
    return CsvEncoding::Utf8;
  }
  constexpr std::array<char, 5> notInWindows1252 = {'\x81', '\x8D', '\x8F',
                                                    '\x90', '\x9D'};
  const bool latin1 = std::ranges::any_of(
      notInWindows1252, [&](char byte) { return bytes.contains(byte); });
  return latin1 ? CsvEncoding::Latin1 : CsvEncoding::Windows1252;
}

Sample sampleOf(QByteArrayView bytes, CsvEncoding encoding) {
  const QByteArrayView start = bytes.first(qMin(bytes.size(), scoredBytes));
  Sample sample{.text = decodeCsv(start, encoding).text,
                .cut = start.size() < bytes.size()};
  if (sample.text.size() > scoredCharacters) {
    sample.text.truncate(scoredCharacters);
    sample.cut = true;
  }
  return sample;
}

void addRecord(QStringView text, const CsvRecord &record, Candidate candidate,
               Reading &reading) {
  for (const CsvField &field : record.fields) {
    const QString value =
        csvValue(text.sliced(field.start, field.length), candidate.quotes);
    reading.numbers += isCsvNumber(value, candidate.decimal) ? 1 : 0;
    if (reading.fieldCounts.isEmpty()) {
      reading.firstValues.append(value);
    }
  }
  reading.fieldCounts.append(record.fields.size());
}

Reading readCandidate(const Sample &sample, Candidate candidate) {
  const QStringView text = sample.text;
  CsvReader reader(text, candidate.separator, candidate.quotes);
  Reading reading;
  while (reading.fieldCounts.size() < scoredRecords) {
    const std::optional<CsvRecord> record = reader.next();
    if (!record) {
      // An error at the end of a cut text is in the record that the cut
      // splits.
      reading.failed = reader.error().has_value() &&
                       (!sample.cut || reader.position() != text.size());
      break;
    }
    const bool splitByTheCut = sample.cut && record->lineEndLength == 0;
    if (splitByTheCut) {
      break;
    }
    addRecord(text, *record, candidate, reading);
  }
  return reading;
}

bool allEqual(const QList<qsizetype> &counts) {
  return std::ranges::all_of(
      counts, [&](qsizetype count) { return count == counts.first(); });
}

qsizetype scoreOf(const Reading &reading) {
  if (reading.failed || reading.fieldCounts.isEmpty()) {
    return 0;
  }
  qsizetype score = reading.fieldCounts.size();
  for (qsizetype index = 1; index < reading.fieldCounts.size(); ++index) {
    score += reading.fieldCounts.at(index);
  }
  if (allEqual(reading.fieldCounts) && reading.fieldCounts.first() >= 2) {
    score += allEqualPoints;
  }
  return score + qMin(reading.numbers, numberPointsLimit);
}

CsvHeader headerOf(const Reading &reading, CsvDecimal decimal) {
  const bool titles =
      !reading.fieldCounts.isEmpty() && allEqual(reading.fieldCounts) &&
      std::ranges::none_of(reading.firstValues, [&](const QString &value) {
        return value.isEmpty() || isCsvNumber(value, decimal);
      });
  return titles ? CsvHeader::On : CsvHeader::Off;
}

} // namespace

CsvFormat detectCsvFormat(QByteArrayView bytes) {
  const CsvEncoding encoding = detectEncoding(bytes);
  const Sample sample = sampleOf(bytes, encoding);
  Candidate best = candidates.front();
  Reading bestReading;
  qsizetype bestScore = -1;
  for (const Candidate &candidate : candidates) {
    Reading reading = readCandidate(sample, candidate);
    const qsizetype score = scoreOf(reading);
    if (score > bestScore) {
      best = candidate;
      bestReading = std::move(reading);
      bestScore = score;
    }
  }
  return {.encoding = encoding,
          .separator = best.separator,
          .quotes = best.quotes,
          .decimal = best.decimal,
          .header = headerOf(bestReading, best.decimal)};
}
