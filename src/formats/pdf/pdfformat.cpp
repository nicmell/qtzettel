#include "pdfformat.h"

#include "filenames.h"

using namespace Qt::StringLiterals;

namespace {

// readFacts() gives other facts for the same file.
constexpr int factsVersionNumber = 1;

} // namespace

QString PdfFormat::id() const { return pdfFormatId.toString(); }

QStringList PdfFormat::extensions() const { return {u"pdf"_s}; }

qint64 PdfFormat::factsLimit() const { return 0; }

QByteArray PdfFormat::factsVersion(const FactsContext &) const {
  return QByteArray::number(factsVersionNumber);
}

DocumentFacts PdfFormat::readFacts(const FactsSource &source,
                                   const FactsContext &) const {
  DocumentFacts facts;
  facts.title = FileNames::stemOf(source.fileName).toString();
  return facts;
}

std::optional<MergedFile>
PdfFormat::merged(const FileVersions &versions) const {
  return MergedFile{.bytes = versions.ours, .keepsTheirs = true};
}
