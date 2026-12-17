#include "importer.h"

#include "filenames.h"
#include "fileoperations.h"

#include <StorageKit/File.h>
#include <StorageKit/FileInfo.h>

#include <QByteArray>
#include <QIODevice>

namespace {

constexpr qint64 partSize = qint64{1024} * 1024;

// Copies `input` into `output` in parts of 1 MiB, to the end of `input`.
// Stops at `cancel`, or after `limit` bytes. Returns the number of bytes.
std::expected<qint64, CopyError> copyParts(QIODevice &input, QIODevice &output,
                                           const std::atomic_bool &cancel,
                                           qint64 limit) {
  QByteArray part(partSize, Qt::Uninitialized);
  qint64 size = 0;
  while (!cancel) {
    const qint64 read = input.read(part.data(), part.size());
    if (read == 0) {
      return size;
    }
    if (read < 0) {
      return std::unexpected(
          CopyError{.stop = CopyStop::Failed, .message = input.errorString()});
    }
    size += read;
    if (size > limit) {
      return std::unexpected(
          CopyError{.stop = CopyStop::OverLimit, .message = {}});
    }
    if (!writeAll(output, QByteArrayView(part).first(read))) {
      return std::unexpected(
          CopyError{.stop = CopyStop::Failed, .message = output.errorString()});
    }
  }
  return std::unexpected(CopyError{.stop = CopyStop::Cancelled, .message = {}});
}

} // namespace

Importer::Importer(const QUrl &root) : m_root(root) {}

std::expected<ImportedCopy, CopyError>
Importer::copy(const QUrl &source, const QString &folder,
               const std::atomic_bool &cancel, qint64 limit) {
  StorageKit::File input(source);
  const StorageKit::FileInfo info = input.fileInfo();
  const QString shown = info.exists()
                            ? info.fileName()
                            : source.toDisplayString(QUrl::PreferLocalFile);
  const auto failed = [&shown](const QString &reason) {
    return std::unexpected(
        CopyError{.stop = CopyStop::Failed,
                  .message = tr("Could not import %1: %2").arg(shown, reason)});
  };
  if (info.isDir()) {
    return failed(tr("only files can be imported"));
  }
  if (!input.open(QIODevice::ReadOnly)) {
    return failed(input.errorString());
  }
  QString fileName = FileNames::replaceForbidden(info.fileName());
  if (fileName.isEmpty()) {
    fileName = tr("Imported file");
  }
  const QString temporary = temporaryPath(pathIn(folder, fileName));
  StorageKit::File output(m_root, temporary);
  if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
    return failed(output.errorString());
  }
  auto copied = copyParts(input, output, cancel, limit);
  output.close();
  if (copied) {
    if (const auto flushed = flushDrive(m_root, temporary); !flushed) {
      copied = std::unexpected(
          CopyError{.stop = CopyStop::Failed, .message = flushed.error()});
    } else if (cancel) {
      // IMP-05: after the end of the app, nothing else removes the file.
      copied = std::unexpected(
          CopyError{.stop = CopyStop::Cancelled, .message = {}});
    }
  }
  if (!copied) {
    discard(temporary);
    if (copied.error().stop == CopyStop::Failed) {
      return failed(copied.error().message);
    }
    return std::unexpected(copied.error());
  }
  return ImportedCopy{
      .temporary = temporary, .fileName = fileName, .size = *copied};
}

std::expected<QString, QString> Importer::place(const QString &temporary,
                                                const QString &fileName) {
  const auto path = FileNames::reserve(m_root, parentOf(temporary), fileName);
  if (!path) {
    discard(temporary);
    return std::unexpected(path.error());
  }
  if (!m_root.rename(temporary, *path)) {
    discard(temporary);
    // Another program can write into the empty file in this time.
    if (StorageKit::File(m_root, *path).fileInfo().size() == 0) {
      m_root.remove(*path);
    }
    return std::unexpected(tr("Could not import %1").arg(*path));
  }
  return *path;
}

void Importer::discard(const QString &temporary) {
  // Best effort: the sync ignores a temporary file that stays.
  m_root.remove(temporary);
}
