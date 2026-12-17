#pragma once

#include "documentfacts.h"
#include "repository.h"
#include "repositoryconfig.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QDateTime>
#include <QIODevice>
#include <QString>
#include <QStringList>

#include <atomic>
#include <expected>
#include <optional>

// The file that a format reads for the index.
struct FactsSource {
  // With its extension.
  QString fileName;
  QDateTime modified;
  // Open for reading.
  QIODevice *file = nullptr;
  // True once nobody waits for the facts: a format that reads for long stops
  // then. Never null.
  const std::atomic_bool *cancelled = nullptr;
};

// What the facts of a format can depend on, besides the file.
struct FactsContext {
  const RepositoryConfig *config = nullptr;
  TitleSource titleSource = TitleSource::Default;
};

// D25: a mark that a note keeps in its file.
enum class Mark {
  Pinned,
  Bookmarked,
};

// What a new file starts from.
struct NewFileRequest {
  // Empty when the date format of the repository names the file.
  QString title;
  const RepositoryProperties *properties = nullptr;
  QDateTime now;
  // The names that the folder of the new file holds.
  QStringList names;
};

// A new file: a name that its folder does not hold yet, and its content.
struct NewFile {
  QString fileName;
  QByteArray bytes;
};

// The versions of a file that both sides of a sync changed or added.
struct FileVersions {
  // None when both sides added the file.
  std::optional<QByteArray> ancestor;
  QByteArray ours;
  QByteArray theirs;
};

// A file that a format merged.
struct MergedFile {
  QByteArray bytes;
  // True when the sync also writes `theirs` as a conflict copy.
  bool keepsTheirs = false;
};

// What the core asks a format of files. The worker thread of the workspace and
// the threads of the syncs call it, and the formats hold no state, so a
// registry needs no lock.
class DocumentFormat {
public:
  DocumentFormat() = default;
  virtual ~DocumentFormat();
  DocumentFormat(const DocumentFormat &) = delete;
  DocumentFormat &operator=(const DocumentFormat &) = delete;
  DocumentFormat(DocumentFormat &&) = delete;
  DocumentFormat &operator=(DocumentFormat &&) = delete;

  // A stored name, such as "markdown". Never change it.
  [[nodiscard]] virtual QString id() const = 0;
  // Lower case, with no dot. The first one is the extension of a new file.
  [[nodiscard]] virtual QStringList extensions() const = 0;
  // D25: true for a format whose files are notes, with pin, bookmark and tags.
  [[nodiscard]] virtual bool isNote() const { return false; }
  // The largest file whose content the index reads.
  [[nodiscard]] virtual qint64 factsLimit() const = 0;
  // True: the scan stores the file with its name only, and asks for the facts
  // later, on a thread of its own.
  [[nodiscard]] virtual bool readsFactsLater() const { return false; }
  // Two equal values mean that readFacts() gives the same facts for a file.
  [[nodiscard]] virtual QByteArray
  factsVersion(const FactsContext &context) const = 0;
  // Gives facts also for broken content, with the file name as title.
  [[nodiscard]] virtual DocumentFacts
  readFacts(const FactsSource &source, const FactsContext &context) const = 0;
  // The bytes of a file with `mark` set or cleared. A format with no marks
  // refuses.
  [[nodiscard]] virtual std::expected<QByteArray, QString>
  withMark(QByteArrayView bytes, Mark mark, bool marked) const;
  // A format that makes no new files refuses.
  [[nodiscard]] virtual std::expected<NewFile, QString>
  newFile(const NewFileRequest &request) const;
  // The merge of a file in a sync. None: the sync merges the file by lines.
  [[nodiscard]] virtual std::optional<MergedFile>
  merged(const FileVersions &versions) const;
};
