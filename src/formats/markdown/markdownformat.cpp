#include "markdownformat.h"

#include "filenames.h"
#include "frontmatter.h"
#include "notemetadata.h"
#include "textfile.h"
#include "textvariables.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

#include <utility>

using namespace Qt::StringLiterals;

namespace {

// A new version makes the next scan read every note again. It goes up when
// readMetadata() gives other facts for the same file.
constexpr int factsVersionNumber = 1;

// FMT-07: the scan of one note of 200 MB took 23 s and 5.7 GB in version 1.
constexpr qint64 mebibyte = qint64{1024} * 1024;
constexpr qint64 factsLimitBytes = 16 * mebibyte;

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
  NoteMetadata metadata =
      readMetadata({.fileName = source.fileName,
                    .modified = source.modified,
                    .text = decodeText(source.file->readAll()).text},
                   *context.config, context.titleSource);
  return std::move(static_cast<DocumentFacts &>(metadata));
}

std::expected<QByteArray, QString>
MarkdownFormat::withMark(QByteArrayView bytes, Mark mark, bool marked) const {
  const DecodedText decoded = decodeText(bytes);
  const auto text = Frontmatter::withValue(
      decoded.text, {.key = mark == Mark::Pinned ? u"pin"_s : u"bookmark"_s,
                     .value = marked ? u"true"_s : u"false"_s});
  if (!text) {
    return std::unexpected(text.error());
  }
  return encodeText(*text, decoded.file);
}

std::expected<NewFile, QString>
MarkdownFormat::newFile(const NewFileRequest &request) const {
  const RepositoryProperties &properties = *request.properties;
  if (request.title.trimmed().isEmpty() && properties.dateFormat.isEmpty()) {
    return std::unexpected(tr("A new note needs a title"));
  }
  const NewNoteName name =
      FileNames::newNoteName(request.title, properties, request.now);
  const QString fileName = FileNames(request.names).takeFileName(name.fileName);
  return NewFile{
      .fileName = fileName,
      .bytes = replaceVariables(properties.defaultText, {.title = request.title,
                                                         .id = name.id,
                                                         .fileName = fileName,
                                                         .now = request.now})
                   .toUtf8()};
}

std::expected<QString, QString>
createNote(FileStore &store, const NewNote &note,
           const RepositoryProperties &properties, const QDateTime &now) {
  const auto entries = store.list(note.folder);
  if (!entries) {
    return std::unexpected(entries.error());
  }
  QStringList names;
  names.reserve(entries->size());
  for (const StorageKit::FileInfo &entry : *entries) {
    names.append(entry.fileName());
  }
  const auto file = MarkdownFormat().newFile({.title = note.title,
                                              .properties = &properties,
                                              .now = now,
                                              .names = names});
  if (!file) {
    return std::unexpected(file.error());
  }
  return store.create(note.folder, file->fileName,
                      note.text ? note.text->toUtf8() : file->bytes);
}
