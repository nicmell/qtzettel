#include "csvdocumentformat.h"

#include "csvdetector.h"
#include "csvencoding.h"
#include "csvfilemerge.h"
#include "csvformat.h"
#include "csvreader.h"
#include "filenames.h"
#include "repository.h"

#include <QByteArray>
#include <QLocale>
#include <QStringView>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// A new version makes the next scan read every table again. It goes up when
// readFacts() gives other facts for the same file.
constexpr int factsVersionNumber = 2;
constexpr qint64 mebibyte = qint64{1024} * 1024;
constexpr qint64 factsLimitBytes = 16 * mebibyte;
constexpr qsizetype maxSearchText = qsizetype{1024} * 1024;

// Appends the values of `record` to `text`, with a space between two values,
// until the text is maxSearchText long.
void appendValues(QString &text, QStringView decoded, const CsvRecord &record,
                  CsvQuotes quotes) {
  for (const CsvField &field : record.fields) {
    if (text.size() >= maxSearchText) {
      return;
    }
    if (!text.isEmpty()) {
      text += u' ';
    }
    text += csvValue(decoded.sliced(field.start, field.length), quotes);
  }
}

} // namespace

QString CsvDocumentFormat::id() const { return u"csv"_s; }

QStringList CsvDocumentFormat::extensions() const {
  return {u"csv"_s, u"tsv"_s};
}

qint64 CsvDocumentFormat::factsLimit() const { return factsLimitBytes; }

QByteArray CsvDocumentFormat::factsVersion(const FactsContext &) const {
  return QByteArray::number(factsVersionNumber);
}

DocumentFacts CsvDocumentFormat::readFacts(const FactsSource &source,
                                           const FactsContext &) const {
  DocumentFacts facts;
  facts.title = FileNames::stemOf(source.fileName).toString();
  const QByteArray bytes = source.file->readAll();
  const CsvFormat format = detectCsvFormat(bytes);
  const CsvText decoded = decodeCsv(bytes, format.encoding);
  CsvReader reader(decoded.text, format.separator, format.quotes);
  qsizetype records = 0;
  qsizetype columns = 0;
  while (const std::optional<CsvRecord> record = reader.next()) {
    ++records;
    columns = std::max(columns, record->fields.size());
    appendValues(facts.text, decoded.text, *record, format.quotes);
  }
  facts.text.truncate(maxSearchText);
  if (!decoded.valid || reader.error()) {
    facts.preview = QLocale().formattedDataSize(bytes.size());
    return facts;
  }
  const qsizetype rows = format.header == CsvHeader::On ? records - 1 : records;
  facts.preview = countsText(columns, rows);
  return facts;
}

QString CsvDocumentFormat::countsText(qsizetype columns, qsizetype rows) {
  const QString columnCount =
      columns == 1 ? tr("1 column") : tr("%1 columns").arg(columns);
  const QString rowCount = rows == 1 ? tr("1 row") : tr("%1 rows").arg(rows);
  return tr("%1, %2").arg(columnCount, rowCount);
}

std::expected<NewFile, QString>
CsvDocumentFormat::newFile(const NewFileRequest &request) const {
  RepositoryProperties properties = *request.properties;
  if (request.title.trimmed().isEmpty() && properties.dateFormat.isEmpty()) {
    return std::unexpected(tr("A new table needs a title"));
  }
  properties.extension = u"csv"_s;
  const NewNoteName name =
      FileNames::newNoteName(request.title, properties, request.now);
  return NewFile{.fileName =
                     FileNames(request.names).takeFileName(name.fileName),
                 .bytes = ",,\n"_ba};
}

std::optional<MergedFile>
CsvDocumentFormat::merged(const FileVersions &versions) const {
  std::optional<QByteArray> bytes = mergeCsvFiles(versions);
  if (!bytes) {
    return MergedFile{.bytes = versions.ours, .keepsTheirs = true};
  }
  return MergedFile{.bytes = *std::move(bytes), .keepsTheirs = false};
}
