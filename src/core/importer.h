#pragma once

#include <StorageKit/Dir.h>

#include <QCoreApplication>
#include <QString>
#include <QUrl>

#include <atomic>
#include <expected>

// Why copy() stopped.
enum class CopyStop {
  Failed,
  Cancelled,
  // The source has more bytes than the limit of the copy.
  OverLimit,
};

struct CopyError {
  CopyStop stop = CopyStop::Failed;
  // Empty for a cancel and for the limit.
  QString message;
};

// A source in a temporary file of its target folder, which the sync ignores.
struct ImportedCopy {
  QString temporary;
  // The name of the source, with no forbidden character.
  QString fileName;
  qint64 size = 0;
};

// IMP-03 and IMP-05: copies files of the user into a folder of a repository.
// It never replaces a file, and a failed copy leaves nothing.
class Importer {
  Q_DECLARE_TR_FUNCTIONS(Importer)

public:
  // `root` is the root of the repository.
  explicit Importer(const QUrl &root);

  // Copies `source` into a temporary file in `folder`, in parts of 1 MiB, and
  // flushes it to the drive. Stops at `cancel`, or after `limit` bytes.
  [[nodiscard]] std::expected<ImportedCopy, CopyError>
  copy(const QUrl &source, const QString &folder,
       const std::atomic_bool &cancel, qint64 limit);
  // Renames `temporary` to `fileName` in its folder, or to the first free
  // name after it. Returns the new path.
  std::expected<QString, QString> place(const QString &temporary,
                                        const QString &fileName);
  // Removes the temporary file of a copy that goes nowhere.
  void discard(const QString &temporary);

private:
  StorageKit::Dir m_root;
};
