#include "markdownformat.h"

#include "notemetadata.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringConverter>
#include <QStringDecoder>

#include <utility>

using namespace Qt::StringLiterals;

namespace {

// A new version makes the next scan read every note again. It goes up when
// readMetadata() gives other facts for the same file.
constexpr int factsVersionNumber = 1;

// FMT-07: the scan of one note of 200 MB took 23 s and 5.7 GB in version 1.
constexpr qint64 mebibyte = qint64{1024} * 1024;
constexpr qint64 factsLimitBytes = 16 * mebibyte;

// Q-36: `bytes` in UTF-8, or in the encoding of their byte order mark, with
// LF line endings.
QString textOf(QByteArrayView bytes) {
  QStringDecoder decoder(
      QStringConverter::encodingForData(bytes).value_or(QStringConverter::Utf8),
      QStringDecoder::Flag::Stateless);
  QString text = decoder.decode(bytes);
  text.replace(u"\r\n"_s, u"\n"_s);
  return text;
}

} // namespace

QString MarkdownFormat::id() const { return u"markdown"_s; }

QStringList MarkdownFormat::extensions() const {
  return {u"md"_s,    u"txt"_s,   u"text"_s,   u"mkd"_s,     u"mdwn"_s,
          u"mdown"_s, u"mdtxt"_s, u"mdtext"_s, u"markdown"_s};
}

bool MarkdownFormat::isNote() const { return true; }

qint64 MarkdownFormat::factsLimit() const { return factsLimitBytes; }

QByteArray MarkdownFormat::factsVersion(const FactsContext &context) const {
  return QJsonDocument(
             QJsonObject{
                 {u"version"_s, factsVersionNumber},
                 {u"uid_regex"_s, context.config->uidRegex()},
                 {u"excluded_tags"_s,
                  QJsonArray::fromStringList(context.config->excludedTags())},
                 {u"title_source"_s, static_cast<int>(context.titleSource)},
             })
      .toJson(QJsonDocument::Compact);
}

DocumentFacts MarkdownFormat::readFacts(const FactsSource &source,
                                        const FactsContext &context) const {
  NoteMetadata metadata = readMetadata({.fileName = source.fileName,
                                        .modified = source.modified,
                                        .text = textOf(source.file->readAll())},
                                       *context.config, context.titleSource);
  return std::move(static_cast<DocumentFacts &>(metadata));
}
