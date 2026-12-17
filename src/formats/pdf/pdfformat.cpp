#include "pdfformat.h"

#include "filenames.h"

#include <QPdfDocument>
#include <QPdfSelection>

#include <chrono>
#include <thread>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// readFacts() gives other facts for the same file.
constexpr int factsVersionNumber = 2;

constexpr qint64 largestRead = qint64{256} * 1024 * 1024;

// The text of a file in the index.
constexpr qsizetype maxTextLength = qsizetype{4} * 1024 * 1024;

bool isLocked(QPdfDocument::Error error) {
  return error == QPdfDocument::Error::IncorrectPassword ||
         error == QPdfDocument::Error::UnsupportedSecurityScheme;
}

} // namespace

QString PdfFormat::id() const { return pdfFormatId.toString(); }

QStringList PdfFormat::extensions() const { return {u"pdf"_s}; }

qint64 PdfFormat::factsLimit() const { return largestRead; }

bool PdfFormat::readsFactsLater() const { return true; }

QByteArray PdfFormat::factsVersion(const FactsContext &) const {
  return QByteArray::number(factsVersionNumber);
}

DocumentFacts PdfFormat::readFacts(const FactsSource &source,
                                   const FactsContext &) const {
  DocumentFacts facts;
  facts.title = FileNames::stemOf(source.fileName).toString();
  QPdfDocument pdf;
  pdf.load(source.file);
  // A load of the engine can give its error to this one: README.md, "Second
  // pass".
  if (pdf.status() != QPdfDocument::Status::Ready) {
    pdf.close();
    pdf.load(source.file);
  }
  if (isLocked(pdf.error())) {
    facts.preview = tr("Locked");
    return facts;
  }
  if (pdf.status() != QPdfDocument::Status::Ready) {
    return facts;
  }
  const QString title =
      pdf.metaData(QPdfDocument::MetaDataField::Title).toString().trimmed();
  if (!title.isEmpty()) {
    facts.title = title;
  }
  const int pages = pdf.pageCount();
  facts.preview = pages == 1 ? tr("1 page") : tr("%1 pages").arg(pages);
  for (int page = 0; page < pages && facts.text.size() < maxTextLength &&
                     !source.cancelled->load();
       ++page) {
    if (page > 0) {
      facts.text += u'\n';
    }
    facts.text += pdf.getAllText(page).text();
    // The lock of Qt PDF is not fair: README.md, "PDF".
    std::this_thread::sleep_for(1ms);
  }
  facts.text.truncate(maxTextLength);
  return facts;
}

std::optional<MergedFile>
PdfFormat::merged(const FileVersions &versions) const {
  return MergedFile{.bytes = versions.ours, .keepsTheirs = true};
}
