#pragma once

#include "documentfacts.h"
#include "repository.h"
#include "repositoryconfig.h"

#include <QByteArray>
#include <QDateTime>
#include <QIODevice>
#include <QString>
#include <QStringList>

#include <optional>

// The file that a format reads for the index.
struct FactsSource {
  // With its extension.
  QString fileName;
  QDateTime modified;
  // Open for reading.
  QIODevice *file = nullptr;
};

// What the facts of a format can depend on, besides the file.
struct FactsContext {
  const RepositoryConfig *config = nullptr;
  TitleSource titleSource = TitleSource::Default;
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
  // Two equal values mean that readFacts() gives the same facts for a file.
  [[nodiscard]] virtual QByteArray
  factsVersion(const FactsContext &context) const = 0;
  // Gives facts also for broken content, with the file name as title.
  [[nodiscard]] virtual DocumentFacts
  readFacts(const FactsSource &source, const FactsContext &context) const = 0;
  // The merge of a file in a sync. None: the sync merges the file by lines.
  [[nodiscard]] virtual std::optional<MergedFile>
  merged(const FileVersions &versions) const;
};
