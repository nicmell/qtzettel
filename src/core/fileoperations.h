#pragma once

#include <StorageKit/Dir.h>

#include <QByteArray>
#include <QByteArrayView>
#include <QDateTime>
#include <QIODevice>
#include <QString>
#include <QStringView>
#include <QUrl>

#include <expected>

// The folder of `path`, or empty for a path at the root.
QString parentOf(const QString &path);
QString nameOf(const QString &path);
// The path of `name` in `folder`, which is empty for the root.
QString pathIn(const QString &folder, const QString &name);
// True when `path` is `folder` or inside it.
bool isWithin(QStringView path, QStringView folder);
// `stem` and `suffix` as one name of at most 255 bytes of UTF-8, the limit of
// ext4. `stem` loses whole characters at its end. APFS allows 255 UTF-16
// units, which 255 bytes never pass (measured on macOS 26).
QString fittedName(QStringView stem, QStringView suffix);
// `.<name>.<8 hex digits>.tmp` in the folder of `path`. Phase 7 relies on
// this name.
QString temporaryPath(const QString &path);

// True for a symbolic link at `path` of a local `root`. StorageKit follows a
// link, so a link `loop -> .` repeats its folder until ELOOP.
bool isSymbolicLink(const QUrl &root, const QString &path);

// The file work that StorageKit does not have. Each path is relative to the
// current folder of `dir`.

// Writes each byte of `bytes`, or fails.
bool writeAll(QIODevice &device, QByteArrayView bytes);

// Where a write has put the data when it returns.
enum class Sync {
  // In the permanent storage of the drive.
  Drive,
  // In the drive, which can keep it in its cache and write it later. The
  // caller calls flushDrive() after its last write.
  System,
};

// Replaces the file at `path` with `bytes` through a temporary file and a
// rename, or leaves the file as it was. Returns the modification time of the
// new file.
std::expected<QDateTime, QString> safeWrite(StorageKit::Dir &dir,
                                            const QString &path,
                                            QByteArrayView bytes,
                                            Sync sync = Sync::Drive);

// Makes the drive of the file at `path` write its cache to its permanent
// storage.
std::expected<void, QString> flushDrive(const StorageKit::Dir &dir,
                                        const QString &path);

std::expected<QByteArray, QString> readFile(const StorageKit::Dir &dir,
                                            const QString &path);

// Makes each folder of `path` that does not exist.
std::expected<void, QString> makeFolders(StorageKit::Dir &dir,
                                         const QString &path);

// Removes the file or the folder at `path` with all its content, depth first. A
// missing path is no error.
std::expected<void, QString> removeTree(StorageKit::Dir &dir,
                                        const QString &path);
