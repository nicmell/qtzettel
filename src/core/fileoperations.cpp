#include "fileoperations.h"

#include <StorageKit/File.h>
#include <StorageKit/FileInfo.h>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>
#include <QList>
#include <QRandomGenerator>
#include <QStringTokenizer>
#include <QTextBoundaryFinder>
#include <QtLogging>

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

constexpr qsizetype maxNameBytes = 255;
constexpr int randomDigits = 8;
constexpr int hexBase = 16;

QString fileError(const char *text, const QString &path,
                  const QString &reason) {
  return QCoreApplication::translate("FileOperations", text).arg(path, reason);
}

QString pathError(const char *text, const QString &path) {
  return QCoreApplication::translate("FileOperations", text).arg(path);
}

// `.<name>.<8 hex digits>.tmp` in the folder of `path`. Phase 7 relies on
// this name.
QString temporaryPath(const QString &path) {
  const qsizetype slash = path.lastIndexOf(u'/');
  const QString random =
      QString::number(QRandomGenerator::global()->generate(), hexBase)
          .rightJustified(randomDigits, u'0');
  return path.left(slash + 1) +
         fittedName(u'.' + path.mid(slash + 1), u'.' + random + u".tmp"_s);
}

bool writeAll(QIODevice &device, QByteArrayView bytes) {
  while (!bytes.isEmpty()) {
    const qint64 written = device.write(bytes.data(), bytes.size());
    if (written <= 0) {
      return false;
    }
    bytes = bytes.sliced(written);
  }
  return true;
}

bool flush(int handle, Sync sync) {
#ifdef Q_OS_DARWIN
  // F_FULLFSYNC fails on a file system that does not support it.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
  if (sync == Sync::Drive && ::fcntl(handle, F_FULLFSYNC) == 0) {
    return true;
  }
#else
  Q_UNUSED(sync)
#endif
  return ::fsync(handle) == 0;
}

std::expected<void, QString> writeAndFlush(StorageKit::File &file,
                                           QByteArrayView bytes, Sync sync) {
  if (!writeAll(file, bytes)) {
    return std::unexpected(file.errorString());
  }
  if (!flush(file.handle(), sync)) {
    return std::unexpected(qt_error_string(errno));
  }
  return {};
}

} // namespace

QString parentOf(const QString &path) {
  const qsizetype slash = path.lastIndexOf(u'/');
  return slash < 0 ? QString() : path.left(slash);
}

QString nameOf(const QString &path) {
  return path.mid(path.lastIndexOf(u'/') + 1);
}

QString pathIn(const QString &folder, const QString &name) {
  return folder.isEmpty() ? name : folder + u'/' + name;
}

bool isWithin(QStringView path, QStringView folder) {
  return path == folder || (path.startsWith(folder) &&
                            path.sliced(folder.size()).startsWith(u'/'));
}

QString fittedName(QStringView stem, QStringView suffix) {
  const qsizetype room = maxNameBytes - suffix.toUtf8().size();
  if (stem.toUtf8().size() <= room) {
    return stem.toString() + suffix;
  }
  QTextBoundaryFinder characters(QTextBoundaryFinder::Grapheme, stem);
  qsizetype end = 0;
  qsizetype bytes = 0;
  for (qsizetype next = characters.toNextBoundary(); next > 0;
       next = characters.toNextBoundary()) {
    bytes += stem.sliced(end, next - end).toUtf8().size();
    if (bytes > room) {
      break;
    }
    end = next;
  }
  return stem.first(end).toString() + suffix;
}

std::expected<QDateTime, QString> safeWrite(StorageKit::Dir &dir,
                                            const QString &path,
                                            QByteArrayView bytes, Sync sync) {
  const QString temporary = temporaryPath(path);
  StorageKit::File file(dir, temporary);
  if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
    return std::unexpected(
        fileError("Could not write %1: %2", path, file.errorString()));
  }
  const auto written = writeAndFlush(file, bytes, sync);
  file.close();
  // Best effort, below: a temporary file that stays is hidden, and no other
  // write takes its name.
  if (!written) {
    dir.remove(temporary);
    return std::unexpected(
        fileError("Could not write %1: %2", path, written.error()));
  }
  QDateTime modified = file.fileInfo().lastModified();
  if (!dir.rename(temporary, path)) {
    dir.remove(temporary);
    return std::unexpected(pathError("Could not replace %1", path));
  }
  return modified;
}

std::expected<void, QString> flushDrive(const StorageKit::Dir &dir,
                                        const QString &path) {
  StorageKit::File file(dir, path);
  if (!file.open(QIODevice::ReadOnly)) {
    return std::unexpected(
        fileError("Could not open %1: %2", path, file.errorString()));
  }
  if (!flush(file.handle(), Sync::Drive)) {
    return std::unexpected(
        fileError("Could not write %1: %2", path, qt_error_string(errno)));
  }
  return {};
}

std::expected<QByteArray, QString> readFile(const StorageKit::Dir &dir,
                                            const QString &path) {
  StorageKit::File file(dir, path);
  if (!file.open(QIODevice::ReadOnly)) {
    return std::unexpected(
        fileError("Could not open %1: %2", path, file.errorString()));
  }
  return file.readAll();
}

std::expected<void, QString> makeFolders(StorageKit::Dir &dir,
                                         const QString &path) {
  QString folder;
  for (const QStringView name : qTokenize(path, u'/', Qt::SkipEmptyParts)) {
    folder = folder.isEmpty() ? name.toString() : folder + u'/' + name;
    if (!dir.exists(folder) && !dir.mkdir(folder)) {
      return std::unexpected(pathError("Could not make the folder %1", folder));
    }
  }
  return {};
}

std::expected<void, QString> removeTree(StorageKit::Dir &dir,
                                        const QString &path) {
  if (path.isEmpty()) {
    return std::unexpected(
        QCoreApplication::translate("FileOperations", "No path to remove"));
  }
  struct Entry {
    QString path;
    bool listed = false;
  };
  QList<Entry> pending{{.path = path, .listed = false}};
  while (!pending.isEmpty()) {
    Entry &entry = pending.last();
    if (entry.listed) {
      if (!dir.rmdir(entry.path)) {
        return std::unexpected(pathError("Could not remove %1", entry.path));
      }
      pending.removeLast();
      continue;
    }
    // A file, a link or a missing path goes here. remove() fails on a folder.
    if (dir.remove(entry.path) || !dir.exists(entry.path)) {
      pending.removeLast();
      continue;
    }
    StorageKit::Dir folder = dir;
    if (!folder.cd(entry.path)) {
      return std::unexpected(pathError("Could not remove %1", entry.path));
    }
    entry.listed = true;
    const QString parent = entry.path;
    const StorageKit::FileInfoList children = folder.entryInfoList();
    for (const StorageKit::FileInfo &child : children) {
      pending.append(
          {.path = parent + u'/' + child.fileName(), .listed = false});
    }
  }
  return {};
}

bool isSymbolicLink(const QUrl &root, const QString &path) {
  return root.isLocalFile() &&
         QFileInfo(QDir(root.toLocalFile()).filePath(path)).isSymLink();
}
