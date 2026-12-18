#include "documentindex.h"

#include "documentformat.h"
#include "filenames.h"
#include "fileoperations.h"

#include <StorageKit/Dir.h>
#include <StorageKit/File.h>
#include <StorageKit/FileInfo.h>

#include <QCollator>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <optional>
#include <type_traits>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// FMT-06: the version of the tables below, in PRAGMA user_version. Raise it
// with each change of the tables or of their meaning.
constexpr int schemaVersion = 5;

constexpr auto schema = std::to_array<QStringView>({
    u"CREATE TABLE IF NOT EXISTS documents (id INTEGER PRIMARY KEY, path TEXT "
    u"NOT NULL UNIQUE, folder TEXT NOT NULL, file_name TEXT NOT NULL, format "
    u"TEXT NOT NULL, facts_version BLOB NOT NULL, title TEXT NOT NULL, note_id "
    u"TEXT NOT NULL, created INTEGER NOT NULL, modified INTEGER NOT NULL, size "
    u"INTEGER NOT NULL, words INTEGER NOT NULL, characters INTEGER NOT NULL, "
    u"preview TEXT NOT NULL, pinned INTEGER NOT NULL, bookmarked INTEGER NOT "
    u"NULL, pending INTEGER NOT NULL DEFAULT 0)",
    u"CREATE INDEX IF NOT EXISTS documents_by_folder ON documents (folder)",
    u"CREATE INDEX IF NOT EXISTS documents_pending ON documents (path) WHERE "
    u"pending = 1",
    u"CREATE INDEX IF NOT EXISTS documents_by_note_id ON documents (note_id)",
    u"CREATE TABLE IF NOT EXISTS tags (document INTEGER NOT NULL, tag TEXT NOT "
    u"NULL)",
    u"CREATE INDEX IF NOT EXISTS tags_by_document ON tags (document)",
    u"CREATE INDEX IF NOT EXISTS tags_by_tag ON tags (tag)",
    u"CREATE TABLE IF NOT EXISTS tag_names (tag TEXT PRIMARY KEY, display TEXT "
    u"NOT NULL)",
    u"CREATE TABLE IF NOT EXISTS authors (document INTEGER NOT NULL, author "
    u"TEXT NOT NULL, display TEXT NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS authors_by_document ON authors (document)",
    u"CREATE INDEX IF NOT EXISTS authors_by_author ON authors (author)",
    u"CREATE TABLE IF NOT EXISTS attributes (document INTEGER NOT NULL, key "
    u"TEXT NOT NULL, value TEXT NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS attributes_by_document ON attributes "
    u"(document)",
    u"CREATE INDEX IF NOT EXISTS attributes_by_key ON attributes (key)",
    u"CREATE TABLE IF NOT EXISTS links (source INTEGER NOT NULL, target TEXT "
    u"NOT NULL, heading TEXT NOT NULL DEFAULT '', resolved INTEGER)",
    u"CREATE INDEX IF NOT EXISTS links_by_source ON links (source)",
    u"CREATE INDEX IF NOT EXISTS links_by_resolved ON links (resolved)",
    u"CREATE TABLE IF NOT EXISTS headings (document INTEGER NOT NULL, position "
    u"INTEGER NOT NULL, level INTEGER NOT NULL, text TEXT NOT NULL, slug TEXT "
    u"NOT NULL, line INTEGER NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS headings_by_document ON headings (document)",
    u"CREATE VIRTUAL TABLE IF NOT EXISTS documents_fts USING fts5 (title, "
    u"body, tokenize = 'porter unicode61 remove_diacritics 2')",
    u"CREATE VIRTUAL TABLE IF NOT EXISTS words_fts USING fts5 (title, body, "
    u"content = '', contentless_delete = 1, tokenize = 'unicode61 "
    u"remove_diacritics 2')",
});

// The rows of one document in the tables other than documents.
constexpr auto detailDeletions = std::to_array<QStringView>({
    u"DELETE FROM tags WHERE document = ?",
    u"DELETE FROM authors WHERE document = ?",
    u"DELETE FROM attributes WHERE document = ?",
    u"DELETE FROM links WHERE source = ?",
    u"DELETE FROM headings WHERE document = ?",
    u"DELETE FROM documents_fts WHERE rowid = ?",
    u"DELETE FROM words_fts WHERE rowid = ?",
});

constexpr int maximumSnippetTokens = 12;

// The cancel flag of a read that nobody cancels.
const std::atomic_bool notCancelled{false};

constexpr QStringView documentColumns =
    u"path, file_name, format, title, note_id, created, modified, words, "
    u"characters, preview, pinned, bookmarked";

QString failure(const QString &error) {
  return DocumentIndex::tr("The index of the notes failed: %1").arg(error);
}

constexpr QByteArrayView sqliteHeaderStart = "SQLite format 3";
constexpr qsizetype sqliteHeaderSize = 16;
constexpr qsizetype factsVersionBytes = 8;

// GEN-09
bool isNotADatabase(const QString &path) {
  QFile file(path);
  if (file.size() == 0 || !file.open(QIODevice::ReadOnly)) {
    return false;
  }
  const QByteArray header = file.read(sqliteHeaderSize);
  return header.size() != sqliteHeaderSize ||
         !header.startsWith(sqliteHeaderStart);
}

// SQLITE_CORRUPT or SQLITE_NOTADB, also as an extended code.
bool isBroken(const QSqlError &error) {
  constexpr int primaryCode = 0xff;
  constexpr int corrupt = 11;
  constexpr int notADatabase = 26;
  const int code = error.nativeErrorCode().toInt() & primaryCode;
  return code == corrupt || code == notADatabase;
}

// FMT-06: true for a database with tables and another version of the schema,
// or with a body that SQLite cannot read. Its connection closes before the
// return.
std::expected<bool, QString> isOtherVersion(const QString &path) {
  if (!QFileInfo::exists(path)) {
    return false;
  }
  const auto connection = SqlConnection::open(path);
  if (!connection) {
    return std::unexpected(connection.error());
  }
  QSqlQuery tables(connection->database());
  if (!tables.exec(u"SELECT count(*) FROM sqlite_master"_s) || !tables.next()) {
    if (isBroken(tables.lastError())) {
      return true;
    }
    return std::unexpected(failure(tables.lastError().text()));
  }
  if (tables.value(0).toLongLong() == 0) {
    return false;
  }
  auto version = connection->run(u"PRAGMA user_version"_s);
  if (!version || !version->next()) {
    return std::unexpected(
        failure(version ? version->lastError().text() : version.error()));
  }
  return version->value(0).toInt() != schemaVersion;
}

// GEN-09 and FMT-06: a file that is not an SQLite database, that SQLite cannot
// read, or that has the tables of another version of the schema, goes with the
// journal that SQLite keeps next to it. The next scan builds the index again.
std::expected<void, QString> removeIfUnusable(const QString &path) {
  bool unusable = isNotADatabase(path);
  if (!unusable) {
    const auto other = isOtherVersion(path);
    if (!other) {
      return std::unexpected(other.error());
    }
    unusable = *other;
  }
  if (!unusable) {
    return {};
  }
  for (const QString &file : {path, path + u"-journal"_s}) {
    if (QFileInfo::exists(file) && !QFile::remove(file)) {
      return std::unexpected(
          DocumentIndex::tr("Could not remove %1, which is not an index of "
                            "this version of the app")
              .arg(QDir::toNativeSeparators(file)));
    }
  }
  return {};
}

QByteArray storedFactsVersion(const DocumentFormat &format,
                              FactsContext context) {
  return QCryptographicHash::hash(format.factsVersion(context),
                                  QCryptographicHash::Sha256)
      .first(factsVersionBytes);
}

// The stored facts version of each format, for one scan.
class FactsVersions {
public:
  explicit FactsVersions(FactsContext context) : m_context(context) {}

  [[nodiscard]] QByteArray of(const DocumentFormat &format) {
    if (const auto found = m_versions.constFind(&format);
        found != m_versions.cend()) {
      return *found;
    }
    const QByteArray version = storedFactsVersion(format, m_context);
    m_versions.insert(&format, version);
    return version;
  }

private:
  FactsContext m_context;
  QHash<const DocumentFormat *, QByteArray> m_versions;
};

// A file of a format that the scan found.
struct ListedDocument {
  QString path;
  const DocumentFormat *format = nullptr;
  qint64 size = 0;
  QDateTime modified;
};

// The file of a document when the index read it last.
struct StoredStamp {
  qint64 id = 0;
  qint64 size = 0;
  qint64 modified = 0;
  QString format;
  QByteArray factsVersion;
};

// FMT-05
bool isUnchanged(const StoredStamp &stored, const ListedDocument &listed,
                 const QByteArray &factsVersion) {
  return stored.id != 0 && stored.size == listed.size &&
         stored.modified == listed.modified.toMSecsSinceEpoch() &&
         stored.format == listed.format->id() &&
         stored.factsVersion == factsVersion;
}

// The documents of the repository, without the excluded ones (REPO-18) and the
// symbolic links.
std::expected<QList<ListedDocument>, QString>
listDocuments(const FileStore &store, const QUrl &root,
              const RepositoryConfig &config) {
  QList<ListedDocument> documents;
  QStringList folders{QString()};
  while (!folders.isEmpty()) {
    const QString folder = folders.takeLast();
    const auto entries = store.list(folder);
    if (!entries) {
      return std::unexpected(entries.error());
    }
    for (const StorageKit::FileInfo &entry : *entries) {
      const QString path = pathIn(folder, entry.fileName());
      if (config.isExcluded(path) || isSymbolicLink(root, path)) {
        continue;
      }
      if (entry.isDir()) {
        folders.append(path);
      } else if (const DocumentFormat *format =
                     store.formats().formatOf(entry.fileName())) {
        documents.append({.path = path,
                          .format = format,
                          .size = entry.size(),
                          .modified = entry.lastModified()});
      }
    }
  }
  return documents;
}

std::expected<QHash<QString, StoredStamp>, QString>
storedStamps(const SqlConnection &connection) {
  auto query = connection.run(u"SELECT path, id, size, modified, format, "
                              "facts_version FROM documents"_s);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  QHash<QString, StoredStamp> stamps;
  while (query->next()) {
    stamps.insert(
        query->value(u"path"_s).toString(),
        {.id = query->value(u"id"_s).toLongLong(),
         .size = query->value(u"size"_s).toLongLong(),
         .modified = query->value(u"modified"_s).toLongLong(),
         .format = query->value(u"format"_s).toString(),
         .factsVersion = query->value(u"facts_version"_s).toByteArray()});
  }
  return stamps;
}

// The facts of a file, and its stamp before the read.
struct ReadDocument {
  const DocumentFormat *format = nullptr;
  qint64 size = 0;
  QDateTime modified;
  DocumentFacts facts;
  // PDF-11: the second pass reads the facts.
  bool pending = false;
};

// How a read takes the facts of a file.
struct FactsRead {
  const DocumentFormat *format = nullptr;
  FactsContext context;
  // Null for a scan or an update: the facts of a format that reads them later
  // are pending.
  const std::atomic_bool *cancelled = nullptr;
};

// FMT-07: a file over the limit of its format stays closed, and gets its name
// as title, as a pending one does.
std::expected<ReadDocument, QString> readDocument(const StorageKit::Dir &root,
                                                  const QString &path,
                                                  const FactsRead &how) {
  StorageKit::File file(root, path);
  const StorageKit::FileInfo info = file.fileInfo();
  if (!info.isFile()) {
    return std::unexpected(DocumentIndex::tr("No file at %1").arg(path));
  }
  const QString fileName = nameOf(path);
  const DocumentFormat &format = *how.format;
  ReadDocument read{.format = &format,
                    .size = info.size(),
                    .modified = info.lastModified(),
                    .facts = {},
                    .pending = false};
  const bool overLimit = read.size > format.factsLimit();
  read.pending =
      !overLimit && how.cancelled == nullptr && format.readsFactsLater();
  if (overLimit || read.pending) {
    read.facts.title = FileNames::stemOf(fileName).toString();
    return read;
  }
  if (!file.open(QIODevice::ReadOnly)) {
    return std::unexpected(DocumentIndex::tr("Could not open %1: %2")
                               .arg(path, file.errorString()));
  }
  read.facts = format.readFacts(
      {.fileName = fileName,
       .modified = read.modified,
       .file = &file,
       .cancelled = how.cancelled != nullptr ? how.cancelled : &notCancelled},
      how.context);
  return read;
}

// Runs each statement of `statements` with the same values.
std::expected<void, QString> runEach(const SqlConnection &connection,
                                     const QList<QStringView> &statements,
                                     const QVariantList &values) {
  for (const QStringView statement : statements) {
    if (const auto ran = connection.run(statement.toString(), values); !ran) {
      return std::unexpected(failure(ran.error()));
    }
  }
  return {};
}

// Runs `work` in one transaction, which a failure rolls back.
template <typename Work>
std::invoke_result_t<Work> inTransaction(const SqlConnection &connection,
                                         Work work) {
  QSqlDatabase database = connection.database();
  if (!database.transaction()) {
    return std::unexpected(failure(database.lastError().text()));
  }
  // The rollback is best effort: the error to report is the first one.
  std::invoke_result_t<Work> done = work();
  if (!done) {
    database.rollback();
    return done;
  }
  if (!database.commit()) {
    const QString error = database.lastError().text();
    database.rollback();
    done = std::unexpected(failure(error));
  }
  return done;
}

std::expected<qint64, QString>
writeDocumentRow(const SqlConnection &connection, const QString &path,
                 const ReadDocument &read, const QByteArray &factsVersion) {
  const DocumentFacts &facts = read.facts;
  const QDateTime created =
      facts.created.isValid() ? facts.created : read.modified;
  auto query = connection.run(
      u"INSERT INTO documents (path, folder, file_name, format, facts_version, "
      "title, note_id, created, modified, size, words, characters, preview, "
      "pinned, bookmarked, pending) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
      "?, ?, ?, ?, ?) ON CONFLICT (path) DO UPDATE SET folder = "
      "excluded.folder, file_name = excluded.file_name, format = "
      "excluded.format, facts_version = excluded.facts_version, title = "
      "excluded.title, note_id = excluded.note_id, created = excluded.created, "
      "modified = excluded.modified, size = excluded.size, words = "
      "excluded.words, characters = excluded.characters, preview = "
      "excluded.preview, pinned = excluded.pinned, bookmarked = "
      "excluded.bookmarked, pending = excluded.pending RETURNING id"_s,
      {path, parentOf(path), nameOf(path), read.format->id(), factsVersion,
       facts.title, facts.noteId, created.toMSecsSinceEpoch(),
       read.modified.toMSecsSinceEpoch(), read.size, facts.words,
       facts.characters, facts.preview, facts.pinned, facts.bookmarked,
       read.pending});
  if (!query || !query->next()) {
    return std::unexpected(
        failure(query ? query->lastError().text() : query.error()));
  }
  return query->value(0).toLongLong();
}

// Runs statements until one fails.
class Statements {
public:
  explicit Statements(const SqlConnection &connection)
      : m_connection(&connection) {}

  void run(const QString &sql, const QVariantList &values) {
    if (m_error) {
      return;
    }
    if (const auto ran = m_connection->run(sql, values); !ran) {
      m_error = ran.error();
    }
  }

  [[nodiscard]] std::expected<void, QString> result() const {
    if (m_error) {
      return std::unexpected(failure(*m_error));
    }
    return {};
  }

private:
  const SqlConnection *m_connection;
  std::optional<QString> m_error = std::nullopt;
};

std::expected<void, QString> writeDetails(const SqlConnection &connection,
                                          qint64 id,
                                          const DocumentFacts &facts) {
  Statements statements(connection);
  for (const NoteName &tag : facts.tags) {
    statements.run(u"INSERT INTO tags (document, tag) VALUES (?, ?)"_s,
                   {id, tag.key});
    // TAG-05: a tag keeps the first form that a scan saw.
    statements.run(
        u"INSERT OR IGNORE INTO tag_names (tag, display) VALUES (?, ?)"_s,
        {tag.key, tag.display});
  }
  for (const NoteName &author : facts.authors) {
    statements.run(
        u"INSERT INTO authors (document, author, display) VALUES (?, ?, ?)"_s,
        {id, author.key, author.display});
  }
  for (const NoteAttribute &attribute : facts.attributes) {
    for (const QString &value : attribute.values) {
      statements.run(
          u"INSERT INTO attributes (document, key, value) VALUES (?, ?, ?)"_s,
          {id, attribute.key, value});
    }
  }
  for (const QString &target : facts.links) {
    statements.run(u"INSERT INTO links (source, target) VALUES (?, ?)"_s,
                   {id, target});
  }
  for (qsizetype position = 0; position < facts.headings.size(); ++position) {
    const NoteHeading &heading = facts.headings.at(position);
    statements.run(
        u"INSERT INTO headings (document, position, level, text, slug, "
        "line) VALUES (?, ?, ?, ?, ?, ?)"_s,
        {id, position, heading.level, heading.text, heading.slug,
         heading.line});
  }
  // The search reads text in Unicode form C.
  const QVariantList text{id,
                          facts.title.normalized(QString::NormalizationForm_C),
                          facts.text.normalized(QString::NormalizationForm_C)};
  statements.run(
      u"INSERT INTO documents_fts (rowid, title, body) VALUES (?, ?, ?)"_s,
      text);
  statements.run(
      u"INSERT INTO words_fts (rowid, title, body) VALUES (?, ?, ?)"_s, text);
  return statements.result();
}

// The documents of the index for a LinkResolver, with the row of each path.
struct LinkableRows {
  QList<LinkableDocument> documents;
  QHash<QString, qint64> ids;
};

std::expected<LinkableRows, QString>
linkableDocuments(const SqlConnection &connection,
                  const FormatRegistry &formats) {
  auto query =
      connection.run(u"SELECT id, path, note_id, format FROM documents"_s);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  LinkableRows rows;
  while (query->next()) {
    const QString path = query->value(1).toString();
    const DocumentFormat *format = formats.format(query->value(3).toString());
    rows.documents.append({.path = path,
                           .noteId = query->value(2).toString(),
                           .isNote = format != nullptr && format->isNote()});
    rows.ids.insert(path, query->value(0).toLongLong());
  }
  return rows;
}

// A link whose document changed.
struct LinkChange {
  qint64 link = 0;
  std::optional<qint64> resolved = std::nullopt;
  QString fragment;
};

// LINK-11 and LINK-14: stores the document of each link that resolves to one.
std::expected<void, QString> resolveLinks(const SqlConnection &connection,
                                          const FormatRegistry &formats) {
  const auto documents = linkableDocuments(connection, formats);
  if (!documents) {
    return std::unexpected(documents.error());
  }
  const LinkResolver resolver(documents->documents);
  auto query = connection.run(
      u"SELECT l.rowid, d.path, l.target, l.heading, l.resolved FROM links l "
      "JOIN documents d ON d.id = l.source"_s);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  QList<LinkChange> changes;
  while (query->next()) {
    const ResolvedLink link =
        resolver.resolve({.target = query->value(2).toString(),
                          .notePath = query->value(1).toString()});
    const std::optional<qint64> resolved =
        link.kind == LinkKind::Note
            ? std::optional<qint64>(documents->ids.value(link.path))
            : std::nullopt;
    const QVariant stored = query->value(4);
    const std::optional<qint64> storedResolved =
        stored.isNull() ? std::nullopt
                        : std::optional<qint64>(stored.toLongLong());
    if (resolved != storedResolved ||
        link.fragment != query->value(3).toString()) {
      changes.append({.link = query->value(0).toLongLong(),
                      .resolved = resolved,
                      .fragment = link.fragment});
    }
  }
  Statements statements(connection);
  for (const LinkChange &change : std::as_const(changes)) {
    statements.run(
        u"UPDATE links SET resolved = ?, heading = ? WHERE rowid = ?"_s,
        {change.resolved ? QVariant(*change.resolved) : QVariant(),
         change.fragment, change.link});
  }
  return statements.result();
}

std::expected<void, QString> removeDocument(const SqlConnection &connection,
                                            qint64 id) {
  QList<QStringView> statements(detailDeletions.begin(), detailDeletions.end());
  statements.append(u"DELETE FROM documents WHERE id = ?");
  return runEach(connection, statements, {id});
}

std::expected<std::optional<qint64>, QString>
rowIdOf(const SqlConnection &connection, const QString &path) {
  auto query =
      connection.run(u"SELECT id FROM documents WHERE path = ?"_s, {path});
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  if (!query->next()) {
    return std::nullopt;
  }
  return query->value(0).toLongLong();
}

std::expected<void, QString>
removeUnusedTagNames(const SqlConnection &connection) {
  return runEach(
      connection,
      {u"DELETE FROM tag_names WHERE tag NOT IN (SELECT tag FROM tags)"}, {});
}

// Removes the rows of the document at `path`, if it has any.
std::expected<void, QString> removeRowsOf(const SqlConnection &connection,
                                          const QString &path) {
  const auto id = rowIdOf(connection, path);
  if (!id) {
    return std::unexpected(id.error());
  }
  if (!*id) {
    return {};
  }
  return removeDocument(connection, **id);
}

std::expected<void, QString> writeDocument(const SqlConnection &connection,
                                           const QString &path,
                                           const ReadDocument &read,
                                           const QByteArray &factsVersion) {
  const auto id = writeDocumentRow(connection, path, read, factsVersion);
  if (!id) {
    return std::unexpected(id.error());
  }
  const QList<QStringView> deletions(detailDeletions.begin(),
                                     detailDeletions.end());
  if (const auto removed = runEach(connection, deletions, {*id}); !removed) {
    return removed;
  }
  return writeDetails(connection, *id, read.facts);
}

// The format and the facts version of the pending row of `path`, or none.
struct PendingRow {
  const DocumentFormat *format = nullptr;
  QByteArray factsVersion;
};

std::expected<std::optional<PendingRow>, QString>
pendingRowOf(const SqlConnection &connection, const FormatRegistry &formats,
             const QString &path) {
  auto query = connection.run(u"SELECT format, facts_version FROM documents "
                              "WHERE path = ? AND pending = 1"_s,
                              {path});
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  if (!query->next()) {
    return std::nullopt;
  }
  const DocumentFormat *format = formats.format(query->value(0).toString());
  if (format == nullptr) {
    return std::nullopt;
  }
  return PendingRow{.format = format,
                    .factsVersion = query->value(1).toByteArray()};
}

// After the writes of a scan or of an update.
std::expected<void, QString> finishWrites(const SqlConnection &connection,
                                          const FormatRegistry &formats) {
  if (const auto removed = removeUnusedTagNames(connection); !removed) {
    return removed;
  }
  return resolveLinks(connection, formats);
}

IndexedDocument documentOf(const QSqlQuery &query) {
  return {
      .path = query.value(u"path"_s).toString(),
      .fileName = query.value(u"file_name"_s).toString(),
      .format = query.value(u"format"_s).toString(),
      .title = query.value(u"title"_s).toString(),
      .noteId = query.value(u"note_id"_s).toString(),
      .created = QDateTime::fromMSecsSinceEpoch(
          query.value(u"created"_s).toLongLong()),
      .modified = QDateTime::fromMSecsSinceEpoch(
          query.value(u"modified"_s).toLongLong()),
      .words = query.value(u"words"_s).toInt(),
      .characters = query.value(u"characters"_s).toInt(),
      .preview = query.value(u"preview"_s).toString(),
      .pinned = query.value(u"pinned"_s).toBool(),
      .bookmarked = query.value(u"bookmarked"_s).toBool(),
  };
}

std::expected<QList<IndexedDocument>, QString>
documentsWhere(const SqlConnection &connection, const QString &condition,
               const QVariantList &values) {
  auto query = connection.run(u"SELECT "_s + documentColumns +
                                  u" FROM documents WHERE "_s + condition +
                                  u" ORDER BY path"_s,
                              values);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  QList<IndexedDocument> documents;
  while (query->next()) {
    documents.append(documentOf(*query));
  }
  return documents;
}

template <typename Value> int compared(const Value &left, const Value &right) {
  if (left < right) {
    return -1;
  }
  return right < left ? 1 : 0;
}

// NAV-11: compares two documents by one key.
class DocumentComparison {
public:
  DocumentComparison(SortKey key, const OpenCounts &openCounts)
      : m_key(key), m_openCounts(&openCounts) {}

  [[nodiscard]] int operator()(const IndexedDocument &left,
                               const IndexedDocument &right) const {
    switch (m_key) {
    case SortKey::Title:
      return m_collator.compare(left.title, right.title);
    case SortKey::FileName:
      return m_collator.compare(left.fileName, right.fileName);
    case SortKey::Modified:
      return compared(left.modified, right.modified);
    case SortKey::Created:
      return compared(left.created, right.created);
    case SortKey::Words:
      return compared(left.words, right.words);
    case SortKey::OpenCount:
      return compared(m_openCounts->value(left.path),
                      m_openCounts->value(right.path));
    }
    return 0;
  }

private:
  SortKey m_key;
  const OpenCounts *m_openCounts;
  QCollator m_collator;
};

// A stable sort of the documents that `projection` gives for `items`: items
// that compare equal keep their order.
template <typename Item, typename Projection>
void sortByOrder(QList<Item> &items, DocumentOrder order,
                 const OpenCounts &openCounts, Projection projection) {
  const DocumentComparison compare(order.key, openCounts);
  const int sign = order.direction == Qt::AscendingOrder ? 1 : -1;
  std::ranges::stable_sort(
      items,
      [&compare, sign](const IndexedDocument &left,
                       const IndexedDocument &right) {
        return sign * compare(left, right) < 0;
      },
      projection);
}

// FTS5: the text of `term` between double quotes, with each quote doubled. The
// tokenizer makes a phrase of the parts of a text such as `a_b`, `a-b` or
// `a/b` (SRCH-04).
QString ftsPhraseOf(const SearchTerm &term) {
  QString text = term.text;
  text.replace(u'"', u"\"\""_s);
  return u'"' + text + u'"' +
         (term.kind == SearchTerm::Kind::Prefix ? u"*"_s : QString());
}

// A condition of SQL on the table documents, with the values of its
// placeholders.
struct SqlCondition {
  QString sql;
  QVariantList values;
};

SqlCondition conditionOf(const SearchTerm &term) {
  switch (term.kind) {
  case SearchTerm::Kind::Word:
    return {.sql =
                u"id IN (SELECT rowid FROM documents_fts WHERE documents_fts "
                "MATCH ?)"_s,
            .values = {ftsPhraseOf(term)}};
  case SearchTerm::Kind::Prefix:
    // The porter table holds stems, and `organiz*` finds no stem of
    // "organization". The words table holds each word as written.
    return {
        .sql = u"id IN (SELECT rowid FROM words_fts WHERE words_fts MATCH ?)"_s,
        .values = {ftsPhraseOf(term)}};
  case SearchTerm::Kind::Tag: {
    const QString below = term.text + u'/';
    return {.sql = u"id IN (SELECT document FROM tags WHERE tag = ? OR "
                   "substr(tag, 1, length(?)) = ?)"_s,
            .values = {term.text, below, below}};
  }
  case SearchTerm::Kind::Author:
    return {.sql = u"id IN (SELECT document FROM authors WHERE author = ?)"_s,
            .values = {term.text}};
  case SearchTerm::Kind::Attribute:
    return {.sql = u"id IN (SELECT document FROM attributes WHERE key = ? AND "
                   "value = ?)"_s,
            .values = {term.key, term.text}};
  }
  return {};
}

SqlCondition conditionOf(const SearchClause &clause) {
  QStringList parts;
  parts.reserve(clause.terms.size());
  QVariantList values;
  for (const SearchTerm &term : clause.terms) {
    SqlCondition condition = conditionOf(term);
    parts.append(std::move(condition.sql));
    values.append(std::move(condition.values));
  }
  const QString any = u'(' + parts.join(u" OR "_s) + u')';
  return {.sql = clause.excluded ? u"NOT "_s + any : any, .values = values};
}

// SRCH-06: the documents of `folder` and of its subfolders.
SqlCondition folderCondition(const QString &folder) {
  if (folder.isEmpty()) {
    return {.sql = u"1"_s, .values = {}};
  }
  const QString below = folder + u'/';
  return {.sql = u"(folder = ? OR substr(folder, 1, length(?)) = ?)"_s,
          .values = {folder, below, below}};
}

// The words that the snippet of a result marks.
QString snippetMatchOf(const SearchQuery &query) {
  QStringList phrases;
  for (const SearchClause &clause : query.clauses()) {
    for (const SearchTerm &term : clause.terms) {
      const bool textTerm = term.kind == SearchTerm::Kind::Word ||
                            term.kind == SearchTerm::Kind::Prefix;
      if (!clause.excluded && textTerm) {
        phrases.append(ftsPhraseOf(term));
      }
    }
  }
  return phrases.join(u" OR "_s);
}

} // namespace

std::expected<DocumentIndex, QString>
DocumentIndex::open(const AppPaths &paths, const Repository &repository,
                    const FormatRegistry &formats, Clock clock) {
  const QString base = paths.baseUrl().toLocalFile() + u'/';
  const QString path = base + AppPaths::index(repository.id);
  if (const auto removed = removeIfUnusable(path); !removed) {
    return std::unexpected(removed.error());
  }
  auto connection = SqlConnection::open(path);
  if (!connection) {
    return std::unexpected(connection.error());
  }
  QList<QStringView> statements(schema.begin(), schema.end());
  const QString version = u"PRAGMA user_version = %1"_s.arg(schemaVersion);
  statements.append(version);
  if (const auto made = runEach(*connection, statements, {}); !made) {
    return std::unexpected(made.error());
  }
  const QUrl root =
      QUrl::fromLocalFile(base + AppPaths::repository(repository.id));
  return DocumentIndex(std::move(*connection),
                       FileStore(root, formats, std::move(clock)), root,
                       repository.properties.titleSource);
}

DocumentIndex::DocumentIndex(SqlConnection connection, FileStore store,
                             QUrl root, TitleSource titleSource)
    : m_connection(std::move(connection)), m_root(std::move(root)),
      m_store(std::move(store)), m_titleSource(titleSource) {}

std::expected<QStringList, QString> DocumentIndex::scan() {
  const auto config = RepositoryConfig::load(m_root);
  if (!config) {
    return std::unexpected(config.error());
  }
  return inTransaction(m_connection,
                       [this, &config] { return scanIn(*config); });
}

std::expected<void, QString>
DocumentIndex::updateDocument(const QString &path) {
  const auto config = RepositoryConfig::load(m_root);
  if (!config) {
    return std::unexpected(config.error());
  }
  return inTransaction(
      m_connection, [this, &config, &path] { return updateIn(path, *config); });
}

std::expected<QList<IndexedDocument>, QString>
DocumentIndex::documentsIn(const QString &folder, DocumentOrder order,
                           const OpenCounts &openCounts) const {
  auto found = documentsWhere(m_connection, u"folder = ?"_s, {folder});
  if (!found) {
    return std::unexpected(found.error());
  }
  QList<IndexedDocument> documents = std::move(*found);
  sortByOrder(documents, order, openCounts, std::identity());
  std::ranges::stable_partition(documents, [](const IndexedDocument &document) {
    return document.pinned;
  });
  return documents;
}

std::expected<QList<IndexedDocument>, QString>
DocumentIndex::allDocuments() const {
  return documentsWhere(m_connection, u"1"_s, {});
}

std::expected<QList<IndexedDocument>, QString>
DocumentIndex::bookmarkedNotes() const {
  return documentsWhere(m_connection, u"bookmarked = 1"_s, {});
}

std::expected<QList<TagCount>, QString> DocumentIndex::tags() const {
  auto query = m_connection.run(
      u"SELECT t.tag, n.display, COUNT(DISTINCT t.document) FROM tags t JOIN "
      "tag_names n ON n.tag = t.tag GROUP BY t.tag ORDER BY t.tag"_s);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  QList<TagCount> tags;
  while (query->next()) {
    tags.append({.key = query->value(0).toString(),
                 .display = query->value(1).toString(),
                 .notes = query->value(2).toInt()});
  }
  return tags;
}

std::expected<QList<NoteName>, QString> DocumentIndex::authors() const {
  // With min(), SQLite takes the display of the row of the first rowid.
  auto query = m_connection.run(
      u"SELECT author, display, min(rowid) FROM authors GROUP BY author ORDER "
      "BY author"_s);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  QList<NoteName> authors;
  while (query->next()) {
    authors.append({.display = query->value(1).toString(),
                    .key = query->value(0).toString()});
  }
  return authors;
}

std::expected<QStringList, QString>
DocumentIndex::attributeValues(const QString &key) const {
  auto query = m_connection.run(
      u"SELECT DISTINCT value FROM attributes WHERE key = ? ORDER BY value"_s,
      {key});
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  QStringList values;
  while (query->next()) {
    values.append(query->value(0).toString());
  }
  return values;
}

std::expected<QList<NoteHeading>, QString>
DocumentIndex::headings(const QString &path) const {
  auto query = m_connection.run(
      u"SELECT h.level, h.text, h.slug, h.line FROM headings h JOIN documents "
      "d ON d.id = h.document WHERE d.path = ? ORDER BY h.position"_s,
      {path});
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  QList<NoteHeading> headings;
  while (query->next()) {
    headings.append({.level = query->value(0).toInt(),
                     .text = query->value(1).toString(),
                     .slug = query->value(2).toString(),
                     .line = query->value(3).toInt()});
  }
  return headings;
}

std::expected<std::optional<IndexedDocument>, QString>
DocumentIndex::documentAt(const QString &path) const {
  const auto found = documentsWhere(m_connection, u"path = ?"_s, {path});
  if (!found) {
    return std::unexpected(found.error());
  }
  if (found->isEmpty()) {
    return std::nullopt;
  }
  return found->constFirst();
}

std::expected<std::optional<IndexedDocument>, QString>
DocumentIndex::noteWithId(const QString &noteId) const {
  const auto found = documentsWhere(m_connection, u"note_id = ?"_s, {noteId});
  if (!found) {
    return std::unexpected(found.error());
  }
  if (found->isEmpty()) {
    return std::nullopt;
  }
  return found->constFirst();
}

std::expected<QStringList, QString>
DocumentIndex::scanIn(const RepositoryConfig &config) {
  const auto documents = listDocuments(m_store, m_root, config);
  if (!documents) {
    return std::unexpected(documents.error());
  }
  auto stamps = storedStamps(m_connection);
  if (!stamps) {
    return std::unexpected(stamps.error());
  }
  const FactsContext context{.config = &config, .titleSource = m_titleSource};
  FactsVersions versions(context);
  const StorageKit::Dir root(m_root);
  QStringList unreadable;
  for (const ListedDocument &document : *documents) {
    const QByteArray version = versions.of(*document.format);
    const bool unchanged =
        isUnchanged(stamps->value(document.path), document, version);
    // A document that is gone or excluded keeps its stamp in `stamps`.
    stamps->remove(document.path);
    if (unchanged) {
      continue;
    }
    const auto read = readDocument(
        root, document.path,
        {.format = document.format, .context = context, .cancelled = nullptr});
    if (!read) {
      unreadable.append(document.path);
      continue;
    }
    if (const auto written =
            writeDocument(m_connection, document.path, *read, version);
        !written) {
      return std::unexpected(written.error());
    }
  }
  for (const StoredStamp &gone : std::as_const(*stamps)) {
    if (const auto removed = removeDocument(m_connection, gone.id); !removed) {
      return std::unexpected(removed.error());
    }
  }
  if (const auto done = finishWrites(m_connection, m_store.formats()); !done) {
    return std::unexpected(done.error());
  }
  return unreadable;
}

std::expected<void, QString>
DocumentIndex::updateIn(const QString &path, const RepositoryConfig &config) {
  const DocumentFormat *format = config.isExcluded(path)
                                     ? nullptr
                                     : m_store.formats().formatOf(nameOf(path));
  const StorageKit::Dir root(m_root);
  if (format != nullptr && StorageKit::File(root, path).fileInfo().isFile()) {
    const FactsContext context{.config = &config, .titleSource = m_titleSource};
    const auto read = readDocument(
        root, path,
        {.format = format, .context = context, .cancelled = nullptr});
    if (!read) {
      return std::unexpected(read.error());
    }
    if (const auto written = writeDocument(
            m_connection, path, *read, storedFactsVersion(*format, context));
        !written) {
      return written;
    }
  } else if (const auto removed = removeRowsOf(m_connection, path); !removed) {
    return removed;
  }
  return finishWrites(m_connection, m_store.formats());
}

std::expected<int, QString> DocumentIndex::pendingCount() const {
  auto query =
      m_connection.run(u"SELECT count(*) FROM documents WHERE pending = 1"_s);
  if (!query || !query->next()) {
    return std::unexpected(
        failure(query ? query->lastError().text() : query.error()));
  }
  return query->value(0).toInt();
}

std::expected<std::optional<PendingDocument>, QString>
DocumentIndex::nextPending(const QSet<QString> &skipped) const {
  auto query = m_connection.run(
      u"SELECT path, format FROM documents WHERE pending = 1 ORDER BY path"_s);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  while (query->next()) {
    const QString path = query->value(0).toString();
    const DocumentFormat *format =
        m_store.formats().format(query->value(1).toString());
    if (format != nullptr && !skipped.contains(path)) {
      return PendingDocument{.root = m_root,
                             .path = path,
                             .format = format,
                             .titleSource = m_titleSource};
    }
  }
  return std::nullopt;
}

std::expected<PendingFacts, QString>
DocumentIndex::readPending(const PendingDocument &document,
                           const std::atomic_bool &cancelled) {
  const auto config = RepositoryConfig::load(document.root);
  if (!config) {
    return std::unexpected(config.error());
  }
  const auto read = readDocument(
      StorageKit::Dir(document.root), document.path,
      {.format = document.format,
       .context = {.config = &*config, .titleSource = document.titleSource},
       .cancelled = &cancelled});
  if (!read) {
    return std::unexpected(read.error());
  }
  if (cancelled.load()) {
    return std::unexpected(tr("The read of %1 stopped").arg(document.path));
  }
  return PendingFacts{.path = document.path,
                      .size = read->size,
                      .modified = read->modified,
                      .facts = read->facts};
}

std::expected<bool, QString>
DocumentIndex::writePending(const PendingFacts &facts) {
  return inTransaction(
      m_connection, [this, &facts]() -> std::expected<bool, QString> {
        const auto row =
            pendingRowOf(m_connection, m_store.formats(), facts.path);
        if (!row) {
          return std::unexpected(row.error());
        }
        const StorageKit::FileInfo info =
            StorageKit::File(StorageKit::Dir(m_root), facts.path).fileInfo();
        // A file that changed during the read stays pending.
        if (!*row || !info.isFile() || info.size() != facts.size ||
            info.lastModified().toMSecsSinceEpoch() !=
                facts.modified.toMSecsSinceEpoch()) {
          return false;
        }
        const ReadDocument read{.format = (*row)->format,
                                .size = facts.size,
                                .modified = facts.modified,
                                .facts = facts.facts,
                                .pending = false};
        if (const auto written = writeDocument(m_connection, facts.path, read,
                                               (*row)->factsVersion);
            !written) {
          return std::unexpected(written.error());
        }
        if (const auto done = finishWrites(m_connection, m_store.formats());
            !done) {
          return std::unexpected(done.error());
        }
        return true;
      });
}

std::expected<QList<IndexedDocument>, QString>
DocumentIndex::backlinks(const QString &path) const {
  return documentsWhere(
      m_connection,
      u"id IN (SELECT l.source FROM links l JOIN documents t ON t.id "
      "= l.resolved WHERE t.path = ? AND l.source <> "
      "l.resolved)"_s,
      {path});
}

std::expected<LinkResolver, QString> DocumentIndex::linkResolver() const {
  const auto documents = linkableDocuments(m_connection, m_store.formats());
  if (!documents) {
    return std::unexpected(documents.error());
  }
  return LinkResolver(documents->documents);
}

std::expected<QList<SearchResult>, QString>
DocumentIndex::search(const SearchQuery &query, const QString &folder,
                      DocumentOrder order, const OpenCounts &openCounts) const {
  QStringList conditions;
  conditions.reserve(query.clauses().size() + 1);
  QVariantList values;
  SqlCondition limit = folderCondition(folder);
  conditions.append(std::move(limit.sql));
  values.append(std::move(limit.values));
  for (const SearchClause &clause : query.clauses()) {
    SqlCondition condition = conditionOf(clause);
    conditions.append(std::move(condition.sql));
    values.append(std::move(condition.values));
  }
  auto rows = m_connection.run(
      u"SELECT "_s + documentColumns + u" FROM documents WHERE "_s +
          conditions.join(u" AND "_s) + u" ORDER BY path"_s,
      values);
  if (!rows) {
    return std::unexpected(failure(rows.error()));
  }
  QList<SearchResult> results;
  while (rows->next()) {
    results.append({.document = documentOf(*rows), .snippet = {}});
  }
  sortByOrder(results, order, openCounts, &SearchResult::document);
  if (const auto added = addSnippets(query, results); !added) {
    return std::unexpected(added.error());
  }
  return results;
}

std::expected<void, QString>
DocumentIndex::addSnippets(const SearchQuery &query,
                           QList<SearchResult> &results) const {
  const QString match = snippetMatchOf(query);
  const qsizetype count = std::min(results.size(), searchSnippetRows);
  if (match.isEmpty() || count == 0) {
    return {};
  }
  QVariantList values{QString(snippetMatchStart), QString(snippetMatchEnd),
                      maximumSnippetTokens, match};
  values.reserve(values.size() + count);
  QStringList marks;
  marks.reserve(count);
  for (qsizetype row = 0; row < count; ++row) {
    values.append(results.at(row).document.path);
    marks.append(u"?"_s);
  }
  // A document that only words_fts finds has no row here.
  auto rows = m_connection.run(
      u"SELECT documents.path AS path, snippet(documents_fts, -1, ?, ?, "
      "'\u2026', ?) AS snippet FROM documents_fts JOIN documents ON "
      "documents.id = documents_fts.rowid WHERE documents_fts MATCH ? AND "
      "documents.path IN ("_s +
          marks.join(u", "_s) + u')',
      values);
  if (!rows) {
    return std::unexpected(failure(rows.error()));
  }
  QHash<QString, QString> snippets;
  snippets.reserve(count);
  while (rows->next()) {
    snippets.insert(rows->value(u"path"_s).toString(),
                    rows->value(u"snippet"_s).toString());
  }
  for (qsizetype row = 0; row < count; ++row) {
    results[row].snippet = snippets.value(results.at(row).document.path);
  }
  return {};
}
