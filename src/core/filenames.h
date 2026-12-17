#pragma once

#include "formatregistry.h"
#include "repository.h"

#include <StorageKit/Dir.h>
#include <StorageKit/FileInfo.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <expected>

// The name of a new note, and its ID: the date in the date format of the
// repository.
struct NewNoteName {
  QString id;
  QString fileName;
};

// The rules for the names of note files, and the names that one folder holds.
// Two names are one name when they differ only in letter case or in Unicode
// form.
class FileNames {
  Q_DECLARE_TR_FUNCTIONS(FileNames)

public:
  // `names` holds each name of the folder, from its listing.
  explicit FileNames(const QStringList &names);
  // The names of `folder` of `root`, with the names that start with a dot.
  static std::expected<FileNames, QString> inFolder(const StorageKit::Dir &root,
                                                    const QString &folder);
  // NOTE-04 and IMP-03: makes an empty file in `folder` of `root` with `name`,
  // or with the first free name after it. Never replaces a file. Returns its
  // path.
  static std::expected<QString, QString>
  reserve(StorageKit::Dir &root, const QString &folder, const QString &name);

  [[nodiscard]] bool contains(QStringView name) const;
  // `name` when the folder does not hold it, or else the name with a space and
  // the first free number from 2 before the extension. The folder holds the
  // name from then on.
  QString takeFileName(QStringView name);
  // As takeFileName(), with the number at the end.
  QString takeFolderName(QStringView name);
  QString takeFreeName(const StorageKit::FileInfo &entry);

  // NOTE-08: `name` with `_` in place of each control character, each of / \ <
  // > : " | ? * %, and a dot at its start, which hides a file.
  static QString replaceForbidden(QStringView name);
  // `name` without its extension. A name that starts with its only dot has
  // no extension.
  static QStringView stemOf(QStringView name);
  // The text after the last dot of `name`, which stemOf() leaves out.
  static QStringView extensionOf(QStringView name);
  // Q-02: the title and the extension, after the date and a space when the
  // repository has a date format.
  static NewNoteName newNoteName(QStringView title,
                                 const RepositoryProperties &properties,
                                 const QDateTime &now);
  // NOTE-20: `<name> (conflict yyyy-MM-dd HHmmss).<extension>`.
  static QString conflictCopyName(QStringView name, const QDateTime &now);
  // NOTE-08 and NOTE-11: the name that a rename gives to `entry` when the user
  // types `typed`. A file of a format keeps its extension when `typed` has no
  // extension of a format.
  static QString typedName(const StorageKit::FileInfo &entry, QStringView typed,
                           const FormatRegistry &formats);

private:
  QString take(QStringView base, QStringView suffix);

  QSet<QString> m_keys;
};
