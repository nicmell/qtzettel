#pragma once

#include "clock.h"
#include "formatregistry.h"

#include <StorageKit/Dir.h>
#include <StorageKit/FileInfo.h>

#include <QByteArray>
#include <QByteArrayView>
#include <QCoreApplication>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QUrl>

#include <expected>
#include <variant>

// The size, the modification time and a hash of the bytes of a file.
struct FileStamp {
  qint64 size = 0;
  QDateTime modified;
  QByteArray hash;

  friend bool operator==(const FileStamp &, const FileStamp &) = default;
};

// The bytes of a file, and the stamp that a save of new bytes checks.
struct FileContent {
  QByteArray bytes;
  FileStamp stamp;
};

// The file that got the bytes of a save, because the file changed or went
// away after the read.
struct ConflictCopy {
  QString path;
  // The stamp of the copy.
  FileStamp stamp;
};

// A folder that the user asks for in `parent`, with the name that the user
// typed.
struct NewFolder {
  QString parent;
  QString name;
};

// A note or a folder, and the name that the user typed for it.
struct Renaming {
  QString path;
  QString newName;
};

// The file work inside one repository. Each path is relative to the root of the
// repository.
class FileStore {
  Q_DECLARE_TR_FUNCTIONS(FileStore)

public:
  FileStore(const QUrl &root, const FormatRegistry &formats, Clock clock);

  // The formats of the app.
  [[nodiscard]] const FormatRegistry &formats() const;

  // The folders and files of `folder`, with no name that starts with a dot.
  [[nodiscard]] std::expected<StorageKit::FileInfoList, QString>
  list(const QString &folder) const;
  [[nodiscard]] std::expected<FileContent, QString>
  read(const QString &path) const;
  // NOTE-19 and NOTE-20, FMT-03: writes `bytes` to a conflict copy next to the
  // file when the file changed or went away after the read of `stamp`.
  std::expected<std::variant<FileStamp, ConflictCopy>, QString>
  save(const QString &path, QByteArrayView bytes, const FileStamp &stamp);
  // Writes a new file with `bytes` in `folder`, with `fileName` or the first
  // free name after it. Never replaces a file. Returns its path.
  std::expected<QString, QString>
  create(const QString &folder, const QString &fileName, QByteArrayView bytes);
  // Refuses a name that exists. Returns the new path.
  std::expected<QString, QString> rename(const Renaming &renaming);
  // Makes one folder. Returns its path.
  std::expected<QString, QString> makeFolder(const NewFolder &folder);
  // Copies files and folders, with no symbolic link, into `folder` of
  // `target`, which can be this store. Returns the new paths.
  [[nodiscard]] std::expected<QStringList, QString>
  copy(const QStringList &paths, FileStore &target,
       const QString &folder) const;
  // As copy(), and removes the sources. Inside one repository, each item moves
  // with one rename.
  std::expected<QStringList, QString>
  move(const QStringList &paths, FileStore &target, const QString &folder);
  // Removes a note, or a folder with all its content.
  std::expected<void, QString> removeTree(const QString &path);

private:
  StorageKit::Dir m_root;
  const FormatRegistry *m_formats;
  Clock m_clock;
};
