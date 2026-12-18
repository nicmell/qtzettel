#pragma once

#include "apppaths.h"
#include "clock.h"
#include "documentfacts.h"
#include "filestore.h"
#include "formatregistry.h"
#include "linkresolver.h"
#include "localstate.h"
#include "repository.h"
#include "repositoryconfig.h"
#include "searchquery.h"
#include "sqlconnection.h"

#include <QChar>
#include <QCoreApplication>
#include <QDateTime>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <Qt>

#include <atomic>
#include <expected>
#include <optional>

// NAV-11
enum class SortKey {
  Title,
  Modified,
  Created,
  Words,
  FileName,
  OpenCount,
};

struct DocumentOrder {
  SortKey key = SortKey::Modified;
  Qt::SortOrder direction = Qt::DescendingOrder;
};

// A document, as the index holds it.
struct IndexedDocument {
  QString path;
  QString fileName;
  // The ID of its format.
  QString format;
  QString title;
  QString noteId;
  QDateTime created;
  QDateTime modified;
  int words = 0;
  int characters = 0;
  QString preview;
  bool pinned = false;
  bool bookmarked = false;

  friend bool operator==(const IndexedDocument &,
                         const IndexedDocument &) = default;
};

struct TagCount {
  QString key;
  // The first form that a scan saw.
  QString display;
  int notes = 0;
};

// The marks around each match in the snippet of a search result.
inline constexpr QChar snippetMatchStart = u'\u0002';
inline constexpr QChar snippetMatchEnd = u'\u0003';

// The number of the first rows of a search, in its order, that get a snippet.
// "Measures" in README.md says why.
inline constexpr qsizetype searchSnippetRows = 200;

struct SearchResult {
  IndexedDocument document;
  // A part of the text of the document with a match, from the FTS5 function
  // snippet(). Empty for a search with no word.
  QString snippet;

  friend bool operator==(const SearchResult &, const SearchResult &) = default;
};

// PDF-11: a document of a format that reads its facts later, whose facts the
// index does not hold yet, with what a read of them needs.
struct PendingDocument {
  QUrl root;
  QString path;
  const DocumentFormat *format = nullptr;
  TitleSource titleSource = TitleSource::Default;
};

// The facts of a pending document, and the stamp of its file before the read.
struct PendingFacts {
  QString path;
  qint64 size = 0;
  QDateTime modified;
  DocumentFacts facts;
};

// D5: the SQLite index of the documents of a repository, in AppPaths::index()
// of the data folder. The files are the source of truth (GEN-09), so a delete
// of the index loses nothing. The index works on the thread that opens it.
class DocumentIndex {
  Q_DECLARE_TR_FUNCTIONS(DocumentIndex)

public:
  // Makes the file when it is missing, and makes it again when it has the
  // tables of another version (FMT-06). FMT-04: the index holds the files of
  // `formats`. `clock` gives the time to the store of the files.
  static std::expected<DocumentIndex, QString>
  open(const AppPaths &paths, const Repository &repository,
       const FormatRegistry &formats, Clock clock);

  // Reads each document that is new or changed since the last scan, or whose
  // format or facts version changed (FMT-05), and removes the documents that
  // are gone or excluded. A failure keeps the index as it was. Returns the
  // paths of the documents that it could not read.
  std::expected<QStringList, QString> scan();
  // SRCH-08: reads the document at `path` again after a save, or removes it
  // when it is gone or excluded.
  std::expected<void, QString> updateDocument(const QString &path);

  // The documents of `folder`, not of its subfolders. Pinned notes come first
  // (NAV-16).
  [[nodiscard]] std::expected<QList<IndexedDocument>, QString>
  documentsIn(const QString &folder, DocumentOrder order,
              const OpenCounts &openCounts) const;
  // Each document of the repository.
  [[nodiscard]] std::expected<QList<IndexedDocument>, QString>
  allDocuments() const;
  // Q-14: the notes with `bookmark: true` or `star: true`.
  [[nodiscard]] std::expected<QList<IndexedDocument>, QString>
  bookmarkedNotes() const;
  [[nodiscard]] std::expected<QList<TagCount>, QString> tags() const;
  [[nodiscard]] std::expected<QList<NoteName>, QString> authors() const;
  [[nodiscard]] std::expected<QStringList, QString>
  attributeValues(const QString &key) const;
  [[nodiscard]] std::expected<QList<NoteHeading>, QString>
  headings(const QString &path) const;
  [[nodiscard]] std::expected<std::optional<IndexedDocument>, QString>
  documentAt(const QString &path) const;
  [[nodiscard]] std::expected<std::optional<IndexedDocument>, QString>
  noteWithId(const QString &noteId) const;
  // LINK-14 and LST-06: the other documents with a link that resolves to the
  // document at `path`.
  [[nodiscard]] std::expected<QList<IndexedDocument>, QString>
  backlinks(const QString &path) const;
  // SRCH-06 and SRCH-07: the documents of `folder` and of its subfolders that
  // meet `query`.
  [[nodiscard]] std::expected<QList<SearchResult>, QString>
  search(const SearchQuery &query, const QString &folder, DocumentOrder order,
         const OpenCounts &openCounts) const;
  // A resolver for the documents of the index. LINK-11 and REPO-18: an
  // excluded document is not in the index, so a link to it is invalid.
  [[nodiscard]] std::expected<LinkResolver, QString> linkResolver() const;

  // PDF-11: a scan or an update stores a document of a format that reads its
  // facts later with its name only, as pending. README.md, "Second pass".
  [[nodiscard]] std::expected<int, QString> pendingCount() const;
  // The first pending document in the order of the paths that is not in
  // `skipped`, or none.
  [[nodiscard]] std::expected<std::optional<PendingDocument>, QString>
  nextPending(const QSet<QString> &skipped) const;
  // Reads the facts of `document` on the calling thread, which can be any
  // thread. Fails once `cancelled` is true.
  static std::expected<PendingFacts, QString>
  readPending(const PendingDocument &document,
              const std::atomic_bool &cancelled);
  // Writes `facts` while their document is pending and its file has the stamp
  // of the read. False: the document stays pending.
  std::expected<bool, QString> writePending(const PendingFacts &facts);

private:
  DocumentIndex(SqlConnection connection, FileStore store, QUrl root,
                TitleSource titleSource);

  std::expected<QStringList, QString> scanIn(const RepositoryConfig &config);
  std::expected<void, QString> updateIn(const QString &path,
                                        const RepositoryConfig &config);
  [[nodiscard]] std::expected<void, QString>
  addSnippets(const SearchQuery &query, QList<SearchResult> &results) const;

  SqlConnection m_connection;
  QUrl m_root;
  FileStore m_store;
  TitleSource m_titleSource;
};
