#include "filenames.h"

#include "fileoperations.h"
#include "textkey.h"

using namespace Qt::StringLiterals;

namespace {

constexpr QStringView forbiddenCharacters = u"/\\<>:\"|?*%";

// A file name split before the dot of its extension. A name that starts with
// its only dot has no extension.
struct SplitName {
  QStringView stem;
  QStringView suffix;
};

SplitName split(QStringView name) {
  const qsizetype dot = name.lastIndexOf(u'.');
  if (dot <= 0) {
    return {.stem = name, .suffix = {}};
  }
  return {.stem = name.first(dot), .suffix = name.sliced(dot)};
}

} // namespace

FileNames::FileNames(const QStringList &names) {
  m_keys.reserve(names.size());
  for (const QString &name : names) {
    m_keys.insert(comparisonKey(name));
  }
}

std::expected<FileNames, QString>
FileNames::inFolder(const StorageKit::Dir &root, const QString &folder) {
  StorageKit::Dir dir = root;
  if (!dir.cd(folder) || !dir.exists()) {
    return std::unexpected(tr("The folder \"%1\" does not exist").arg(folder));
  }
  const StorageKit::FileInfoList entries = dir.entryInfoList();
  QStringList names;
  names.reserve(entries.size());
  for (const StorageKit::FileInfo &entry : entries) {
    names.append(entry.fileName());
  }
  return FileNames(names);
}

bool FileNames::contains(QStringView name) const {
  return m_keys.contains(comparisonKey(name));
}

QString FileNames::takeFileName(QStringView name) {
  const SplitName parts = split(name);
  return take(parts.stem, parts.suffix);
}

QString FileNames::takeFolderName(QStringView name) { return take(name, {}); }

QString FileNames::takeFreeName(const StorageKit::FileInfo &entry) {
  return entry.isDir() ? takeFolderName(entry.fileName())
                       : takeFileName(entry.fileName());
}

QString FileNames::take(QStringView base, QStringView suffix) {
  QString name = fittedName(base, suffix);
  for (int number = 2; contains(name); ++number) {
    name = fittedName(base, u' ' + QString::number(number) + suffix);
  }
  m_keys.insert(comparisonKey(name));
  return name;
}

QString FileNames::replaceForbidden(QStringView name) {
  QString replaced = name.toString();
  for (QChar &character : replaced) {
    if (character.category() == QChar::Other_Control ||
        forbiddenCharacters.contains(character)) {
      character = u'_';
    }
  }
  if (replaced.startsWith(u'.')) {
    replaced[0] = u'_';
  }
  return replaced;
}

QStringView FileNames::stemOf(QStringView name) { return split(name).stem; }

QStringView FileNames::extensionOf(QStringView name) {
  const QStringView suffix = split(name).suffix;
  return suffix.isEmpty() ? suffix : suffix.sliced(1);
}

NewNoteName FileNames::newNoteName(QStringView title,
                                   const RepositoryProperties &properties,
                                   const QDateTime &now) {
  QString id;
  QString stem = replaceForbidden(title);
  if (!properties.dateFormat.isEmpty()) {
    id = now.toString(properties.dateFormat);
    const QString date = replaceForbidden(id);
    stem = stem.isEmpty() ? date : date + u' ' + stem;
  }
  return {.id = id, .fileName = fittedName(stem, u'.' + properties.extension)};
}

QString FileNames::conflictCopyName(QStringView name, const QDateTime &now) {
  const SplitName parts = split(name);
  return fittedName(parts.stem, u" (conflict "_s +
                                    now.toString(u"yyyy-MM-dd HHmmss") + u')' +
                                    parts.suffix);
}

QString FileNames::typedName(const StorageKit::FileInfo &entry,
                             QStringView typed, const FormatRegistry &formats) {
  QString name = replaceForbidden(typed);
  if (entry.isFile() && formats.formatOf(entry.fileName()) != nullptr &&
      formats.formatOf(name) == nullptr) {
    name += u'.';
    name += extensionOf(entry.fileName());
  }
  return name;
}
