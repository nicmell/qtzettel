#include "documentindex.h"

#include "fileoperations.h"
#include "textfile.h"

#include <StorageKit/Dir.h>
#include <StorageKit/File.h>
#include <StorageKit/FileInfo.h>

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <type_traits>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr auto schema = std::to_array<QStringView>({
    u"CREATE TABLE IF NOT EXISTS notes (id INTEGER PRIMARY KEY, path TEXT NOT "
    u"NULL UNIQUE, folder TEXT NOT NULL, file_name TEXT NOT NULL, title TEXT "
    u"NOT NULL, note_id TEXT NOT NULL, created INTEGER NOT NULL, modified "
    u"INTEGER NOT NULL, size INTEGER NOT NULL, words INTEGER NOT NULL, "
    u"characters INTEGER NOT NULL, preview TEXT NOT NULL, pinned INTEGER NOT "
    u"NULL, bookmarked INTEGER NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS notes_by_folder ON notes (folder)",
    u"CREATE INDEX IF NOT EXISTS notes_by_note_id ON notes (note_id)",
    u"CREATE TABLE IF NOT EXISTS tags (note INTEGER NOT NULL, tag TEXT NOT "
    u"NULL)",
    u"CREATE INDEX IF NOT EXISTS tags_by_note ON tags (note)",
    u"CREATE INDEX IF NOT EXISTS tags_by_tag ON tags (tag)",
    u"CREATE TABLE IF NOT EXISTS tag_names (tag TEXT PRIMARY KEY, display TEXT "
    u"NOT NULL)",
    u"CREATE TABLE IF NOT EXISTS authors (note INTEGER NOT NULL, author TEXT "
    u"NOT NULL, display TEXT NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS authors_by_note ON authors (note)",
    u"CREATE INDEX IF NOT EXISTS authors_by_author ON authors (author)",
    u"CREATE TABLE IF NOT EXISTS attributes (note INTEGER NOT NULL, key TEXT "
    u"NOT NULL, value TEXT NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS attributes_by_note ON attributes (note)",
    u"CREATE INDEX IF NOT EXISTS attributes_by_key ON attributes (key)",
    u"CREATE TABLE IF NOT EXISTS links (source INTEGER NOT NULL, target TEXT "
    u"NOT NULL, heading TEXT NOT NULL DEFAULT '', resolved INTEGER)",
    u"CREATE INDEX IF NOT EXISTS links_by_source ON links (source)",
    u"CREATE INDEX IF NOT EXISTS links_by_resolved ON links (resolved)",
    u"CREATE TABLE IF NOT EXISTS headings (note INTEGER NOT NULL, position "
    u"INTEGER NOT NULL, level INTEGER NOT NULL, text TEXT NOT NULL, slug TEXT "
    u"NOT NULL, line INTEGER NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS headings_by_note ON headings (note)",
    u"CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value TEXT "
    u"NOT NULL)",
    u"CREATE VIRTUAL TABLE IF NOT EXISTS notes_fts USING fts5 (title, body, "
    u"tokenize = 'porter unicode61 remove_diacritics 2')",
    u"CREATE VIRTUAL TABLE IF NOT EXISTS words_fts USING fts5 (title, body, "
    u"content = '', contentless_delete = 1, tokenize = 'unicode61 "
    u"remove_diacritics 2')",
});

// The rows of one document in the tables other than notes.
constexpr auto detailDeletions = std::to_array<QStringView>({
    u"DELETE FROM tags WHERE note = ?",
    u"DELETE FROM authors WHERE note = ?",
    u"DELETE FROM attributes WHERE note = ?",
    u"DELETE FROM links WHERE source = ?",
    u"DELETE FROM headings WHERE note = ?",
    u"DELETE FROM notes_fts WHERE rowid = ?",
    u"DELETE FROM words_fts WHERE rowid = ?",
});

constexpr int maximumSnippetTokens = 12;

constexpr QStringView documentColumns =
    u"path, file_name, title, note_id, created, modified, words, characters, "
    u"preview, pinned, bookmarked";

QString failure(const QString &error) {
  return DocumentIndex::tr("The index of the notes failed: %1").arg(error);
}

// A new version makes each scan read every note again. It goes up when the
// schema changes, or the rows that a note gives.
constexpr int schemaVersion = 3;
constexpr QByteArrayView sqliteHeaderStart = "SQLite format 3";
constexpr qsizetype sqliteHeaderSize = 16;

// The settings that the rows of a note come from. When one of them changes, a
// scan reads every note again.
QString fingerprintOf(const RepositoryConfig &config, TitleSource titleSource) {
  return QString::fromUtf8(
      QJsonDocument(QJsonObject{
                        {u"schema"_s, schemaVersion},
                        {u"uid_regex"_s, config.uidRegex()},
                        {u"excluded_tags"_s,
                         QJsonArray::fromStringList(config.excludedTags())},
                        {u"title_source"_s, static_cast<int>(titleSource)},
                    })
          .toJson(QJsonDocument::Compact));
}

// GEN-09: a file that is not an SQLite database goes, and the next scan
// builds the index again.
std::expected<void, QString> removeIfNotADatabase(const QString &path) {
  QFile file(path);
  if (file.size() == 0 || !file.open(QIODevice::ReadOnly)) {
    return {};
  }
  const QByteArray header = file.read(sqliteHeaderSize);
  file.close();
  if (header.size() == sqliteHeaderSize &&
      header.startsWith(sqliteHeaderStart)) {
    return {};
  }
  if (!file.remove()) {
    return std::unexpected(
        DocumentIndex::tr(
            "Could not remove %1, which is not an SQLite database")
            .arg(QDir::toNativeSeparators(path)));
  }
  return {};
}

// A file of a format that the scan found.
struct ListedDocument {
  QString path;
  qint64 size = 0;
  QDateTime modified;
};

// The file of a document when the index read it last.
struct StoredStamp {
  qint64 id = 0;
  qint64 size = 0;
  qint64 modified = 0;
};

bool isUnchanged(const StoredStamp &stored, const ListedDocument &listed) {
  return stored.id != 0 && stored.size == listed.size &&
         stored.modified == listed.modified.toMSecsSinceEpoch();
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
      } else if (store.formats().formatOf(entry.fileName()) != nullptr) {
        documents.append({.path = path,
                          .size = entry.size(),
                          .modified = entry.lastModified()});
      }
    }
  }
  return documents;
}

std::expected<QHash<QString, StoredStamp>, QString>
storedStamps(const SqlConnection &connection) {
  auto query = connection.run(u"SELECT path, id, size, modified FROM notes"_s);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  QHash<QString, StoredStamp> stamps;
  while (query->next()) {
    stamps.insert(query->value(0).toString(),
                  {.id = query->value(1).toLongLong(),
                   .size = query->value(2).toLongLong(),
                   .modified = query->value(3).toLongLong()});
  }
  return stamps;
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

std::expected<qint64, QString> writeDocumentRow(const SqlConnection &connection,
                                                const FileStamp &stamp,
                                                const QString &path,
                                                const NoteMetadata &metadata) {
  auto query = connection.run(
      u"INSERT INTO notes (path, folder, file_name, title, note_id, created, "
      "modified, size, words, characters, preview, pinned, bookmarked) VALUES "
      "(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT (path) DO UPDATE "
      "SET folder = excluded.folder, file_name = excluded.file_name, title = "
      "excluded.title, note_id = excluded.note_id, created = excluded.created, "
      "modified = excluded.modified, size = excluded.size, words = "
      "excluded.words, characters = excluded.characters, preview = "
      "excluded.preview, pinned = excluded.pinned, bookmarked = "
      "excluded.bookmarked RETURNING id"_s,
      {path, parentOf(path), nameOf(path), metadata.title, metadata.noteId,
       metadata.created.toMSecsSinceEpoch(), stamp.modified.toMSecsSinceEpoch(),
       stamp.size, metadata.words, metadata.characters, metadata.preview,
       metadata.pinned, metadata.bookmarked});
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
                                          const NoteMetadata &metadata) {
  Statements statements(connection);
  for (const NoteName &tag : metadata.tags) {
    statements.run(u"INSERT INTO tags (note, tag) VALUES (?, ?)"_s,
                   {id, tag.key});
    // TAG-05: a tag keeps the first form that a scan saw.
    statements.run(
        u"INSERT OR IGNORE INTO tag_names (tag, display) VALUES (?, ?)"_s,
        {tag.key, tag.display});
  }
  for (const NoteName &author : metadata.authors) {
    statements.run(
        u"INSERT INTO authors (note, author, display) VALUES (?, ?, ?)"_s,
        {id, author.key, author.display});
  }
  for (const NoteAttribute &attribute : metadata.attributes) {
    for (const QString &value : attribute.values) {
      statements.run(
          u"INSERT INTO attributes (note, key, value) VALUES (?, ?, ?)"_s,
          {id, attribute.key, value});
    }
  }
  for (const QString &target : metadata.links) {
    statements.run(u"INSERT INTO links (source, target) VALUES (?, ?)"_s,
                   {id, target});
  }
  for (qsizetype position = 0; position < metadata.headings.size();
       ++position) {
    const NoteHeading &heading = metadata.headings.at(position);
    statements.run(u"INSERT INTO headings (note, position, level, text, slug, "
                   "line) VALUES (?, ?, ?, ?, ?, ?)"_s,
                   {id, position, heading.level, heading.text, heading.slug,
                    heading.line});
  }
  // The search reads text in Unicode form C.
  const QVariantList text{
      id, metadata.title.normalized(QString::NormalizationForm_C),
      metadata.text.normalized(QString::NormalizationForm_C)};
  statements.run(
      u"INSERT INTO notes_fts (rowid, title, body) VALUES (?, ?, ?)"_s, text);
  statements.run(
      u"INSERT INTO words_fts (rowid, title, body) VALUES (?, ?, ?)"_s, text);
  return statements.result();
}

// The notes of the index for a LinkResolver, with the row of each path.
struct LinkableRows {
  QList<LinkableNote> notes;
  QHash<QString, qint64> ids;
};

std::expected<LinkableRows, QString>
linkableNotes(const SqlConnection &connection) {
  auto query = connection.run(u"SELECT id, path, note_id FROM notes"_s);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  LinkableRows rows;
  while (query->next()) {
    const QString path = query->value(1).toString();
    rows.notes.append({.path = path, .noteId = query->value(2).toString()});
    rows.ids.insert(path, query->value(0).toLongLong());
  }
  return rows;
}

// A link whose note changed.
struct LinkChange {
  qint64 link = 0;
  std::optional<qint64> resolved = std::nullopt;
  QString heading;
};

// LINK-11 and LINK-14: stores the note of each link that resolves to one.
std::expected<void, QString> resolveLinks(const SqlConnection &connection) {
  const auto notes = linkableNotes(connection);
  if (!notes) {
    return std::unexpected(notes.error());
  }
  const LinkResolver resolver(notes->notes);
  auto query = connection.run(
      u"SELECT l.rowid, n.path, l.target, l.heading, l.resolved FROM links l "
      "JOIN notes n ON n.id = l.source"_s);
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
            ? std::optional<qint64>(notes->ids.value(link.path))
            : std::nullopt;
    const QVariant stored = query->value(4);
    const std::optional<qint64> storedResolved =
        stored.isNull() ? std::nullopt
                        : std::optional<qint64>(stored.toLongLong());
    if (resolved != storedResolved ||
        link.heading != query->value(3).toString()) {
      changes.append({.link = query->value(0).toLongLong(),
                      .resolved = resolved,
                      .heading = link.heading});
    }
  }
  Statements statements(connection);
  for (const LinkChange &change : std::as_const(changes)) {
    statements.run(
        u"UPDATE links SET resolved = ?, heading = ? WHERE rowid = ?"_s,
        {change.resolved ? QVariant(*change.resolved) : QVariant(),
         change.heading, change.link});
  }
  return statements.result();
}

std::expected<QString, QString>
storedFingerprint(const SqlConnection &connection) {
  auto query =
      connection.run(u"SELECT value FROM settings WHERE key = 'fingerprint'"_s);
  if (!query) {
    return std::unexpected(failure(query.error()));
  }
  return query->next() ? query->value(0).toString() : QString();
}

std::expected<void, QString> storeFingerprint(const SqlConnection &connection,
                                              const QString &fingerprint) {
  return runEach(connection,
                 {u"INSERT OR REPLACE INTO settings (key, value) VALUES "
                  u"('fingerprint', ?)"},
                 {fingerprint});
}

std::expected<void, QString> removeDocument(const SqlConnection &connection,
                                            qint64 id) {
  QList<QStringView> statements(detailDeletions.begin(), detailDeletions.end());
  statements.append(u"DELETE FROM notes WHERE id = ?");
  return runEach(connection, statements, {id});
}

std::expected<std::optional<qint64>, QString>
rowIdOf(const SqlConnection &connection, const QString &path) {
  auto query = connection.run(u"SELECT id FROM notes WHERE path = ?"_s, {path});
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

IndexedDocument documentOf(const QSqlQuery &query) {
  return {
      .path = query.value(u"path"_s).toString(),
      .fileName = query.value(u"file_name"_s).toString(),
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
  auto query =
      connection.run(u"SELECT "_s + documentColumns + u" FROM notes WHERE "_s +
                         condition + u" ORDER BY path"_s,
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

// A condition of SQL on the table notes, with the values of its placeholders.
struct SqlCondition {
  QString sql;
  QVariantList values;
};

SqlCondition conditionOf(const SearchTerm &term) {
  switch (term.kind) {
  case SearchTerm::Kind::Word:
    return {
        .sql = u"id IN (SELECT rowid FROM notes_fts WHERE notes_fts MATCH ?)"_s,
        .values = {ftsPhraseOf(term)}};
  case SearchTerm::Kind::Prefix:
    // The porter table holds stems, and `organiz*` finds no stem of
    // "organization". The words table holds each word as written.
    return {
        .sql = u"id IN (SELECT rowid FROM words_fts WHERE words_fts MATCH ?)"_s,
        .values = {ftsPhraseOf(term)}};
  case SearchTerm::Kind::Tag: {
    const QString below = term.text + u'/';
    return {.sql = u"id IN (SELECT note FROM tags WHERE tag = ? OR "
                   "substr(tag, 1, length(?)) = ?)"_s,
            .values = {term.text, below, below}};
  }
  case SearchTerm::Kind::Author:
    return {.sql = u"id IN (SELECT note FROM authors WHERE author = ?)"_s,
            .values = {term.text}};
  case SearchTerm::Kind::Attribute:
    return {.sql = u"id IN (SELECT note FROM attributes WHERE key = ? AND "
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
  if (const auto removed = removeIfNotADatabase(path); !removed) {
    return std::unexpected(removed.error());
  }
  auto connection = SqlConnection::open(path);
  if (!connection) {
    return std::unexpected(connection.error());
  }
  if (const auto made = runEach(
          *connection, QList<QStringView>(schema.begin(), schema.end()), {});
      !made) {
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
      u"SELECT t.tag, n.display, COUNT(DISTINCT t.note) FROM tags t JOIN "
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
      u"SELECT h.level, h.text, h.slug, h.line FROM headings h JOIN notes n "
      "ON n.id = h.note WHERE n.path = ? ORDER BY h.position"_s,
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
  const QString fingerprint = fingerprintOf(config, m_titleSource);
  const auto stored = storedFingerprint(m_connection);
  if (!stored) {
    return std::unexpected(stored.error());
  }
  QStringList unreadable;
  for (const ListedDocument &document : *documents) {
    const bool unchanged = *stored == fingerprint &&
                           isUnchanged(stamps->value(document.path), document);
    // A document that is gone or excluded keeps its stamp in `stamps`.
    stamps->remove(document.path);
    if (unchanged) {
      continue;
    }
    const auto read = m_store.read(document.path);
    if (!read) {
      unreadable.append(document.path);
      continue;
    }
    if (const auto written = writeDocument(document.path, *read, config);
        !written) {
      return std::unexpected(written.error());
    }
  }
  for (const StoredStamp &gone : std::as_const(*stamps)) {
    if (const auto removed = removeDocument(m_connection, gone.id); !removed) {
      return std::unexpected(removed.error());
    }
  }
  if (const auto done = finishScan(fingerprint); !done) {
    return std::unexpected(done.error());
  }
  return unreadable;
}

std::expected<void, QString>
DocumentIndex::finishScan(const QString &fingerprint) {
  if (const auto removed = removeUnusedTagNames(m_connection); !removed) {
    return removed;
  }
  if (const auto resolved = resolveLinks(m_connection); !resolved) {
    return resolved;
  }
  return storeFingerprint(m_connection, fingerprint);
}

std::expected<void, QString>
DocumentIndex::writeDocument(const QString &path, const FileContent &content,
                             const RepositoryConfig &config) {
  const NoteMetadata metadata =
      readMetadata({.fileName = nameOf(path),
                    .modified = content.stamp.modified,
                    .text = decodeText(content.bytes).text},
                   config, m_titleSource);
  const auto id = writeDocumentRow(m_connection, content.stamp, path, metadata);
  if (!id) {
    return std::unexpected(id.error());
  }
  const QList<QStringView> deletions(detailDeletions.begin(),
                                     detailDeletions.end());
  if (const auto removed = runEach(m_connection, deletions, {*id}); !removed) {
    return removed;
  }
  return writeDetails(m_connection, *id, metadata);
}

std::expected<void, QString>
DocumentIndex::updateIn(const QString &path, const RepositoryConfig &config) {
  const bool isDocument =
      !config.isExcluded(path) &&
      m_store.formats().formatOf(nameOf(path)) != nullptr &&
      StorageKit::File(StorageKit::Dir(m_root), path).fileInfo().isFile();
  if (isDocument) {
    const auto content = m_store.read(path);
    if (!content) {
      return std::unexpected(content.error());
    }
    if (const auto written = writeDocument(path, *content, config); !written) {
      return written;
    }
  } else {
    const auto id = rowIdOf(m_connection, path);
    if (!id) {
      return std::unexpected(id.error());
    }
    if (*id) {
      if (const auto removed = removeDocument(m_connection, **id); !removed) {
        return removed;
      }
    }
  }
  if (const auto removed = removeUnusedTagNames(m_connection); !removed) {
    return removed;
  }
  return resolveLinks(m_connection);
}

std::expected<QList<IndexedDocument>, QString>
DocumentIndex::backlinks(const QString &path) const {
  return documentsWhere(
      m_connection,
      u"id IN (SELECT l.source FROM links l JOIN notes t ON t.id "
      "= l.resolved WHERE t.path = ? AND l.source <> "
      "l.resolved)"_s,
      {path});
}

std::expected<LinkResolver, QString> DocumentIndex::linkResolver() const {
  const auto notes = linkableNotes(m_connection);
  if (!notes) {
    return std::unexpected(notes.error());
  }
  return LinkResolver(notes->notes);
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
      u"SELECT "_s + documentColumns + u" FROM notes WHERE "_s +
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
      u"SELECT notes.path AS path, snippet(notes_fts, -1, ?, ?, '\u2026', ?) "
      "AS snippet FROM notes_fts JOIN notes ON notes.id = notes_fts.rowid "
      "WHERE notes_fts MATCH ? AND notes.path IN ("_s +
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
