#pragma once

#include <StorageKit/Dir.h>

#include <QByteArray>
#include <QByteArrayView>
#include <QDateTime>
#include <QString>

#include <expected>

// The file work that StorageKit does not have. Each path is relative to the
// current folder of `dir`.

// Replaces the file at `path` with `bytes` through a temporary file and a
// rename, or leaves the file as it was. Returns the modification time of the
// new file.
std::expected<QDateTime, QString>
safeWrite(StorageKit::Dir &dir, const QString &path, QByteArrayView bytes);

std::expected<QByteArray, QString> readFile(const StorageKit::Dir &dir,
                                            const QString &path);

// Makes each folder of `path` that does not exist.
std::expected<void, QString> makeFolders(StorageKit::Dir &dir,
                                         const QString &path);

// Removes the file or the folder at `path` with all its content, depth first. A
// missing path is no error.
std::expected<void, QString> removeTree(StorageKit::Dir &dir,
                                        const QString &path);
