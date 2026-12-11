#include "filenames.h"

#include "dateformatter.h"
#include "fileoperations.h"

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace {

constexpr QStringView forbiddenCharacters = u"/\\<>:\"|?*%";

constexpr auto noteExtensions =
    std::to_array<QStringView>({u"md", u"org", u"txt", u"text", u"mkd", u"mdwn",
                                u"mdown", u"mdtxt", u"mdtext", u"markdown"});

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

QStringView extensionOf(QStringView name) {
  const QStringView suffix = split(name).suffix;
  return suffix.isEmpty() ? suffix : suffix.sliced(1);
}

QString key(QStringView name) {
  return name.toString()
      .normalized(QString::NormalizationForm_C)
      .toCaseFolded();
}

} // namespace

FileNames::FileNames(const QStringList &names) {
  m_keys.reserve(names.size());
  for (const QString &name : names) {
    m_keys.insert(key(name));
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
  return m_keys.contains(key(name));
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
  m_keys.insert(key(name));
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

bool FileNames::isNoteExtension(QStringView extension) {
  return std::ranges::any_of(noteExtensions, [extension](QStringView known) {
    return extension.compare(known, Qt::CaseInsensitive) == 0;
  });
}

bool FileNames::isNoteName(QStringView name) {
  return isNoteExtension(extensionOf(name));
}

NewNoteName FileNames::newNoteName(QStringView title,
                                   const RepositoryProperties &properties,
                                   const QDateTime &now) {
  QString id;
  QString stem = replaceForbidden(title);
  if (!properties.dateFormat.isEmpty()) {
    id = DateFormatter(properties.dateFormat).format(now);
    const QString date = replaceForbidden(id);
    stem = stem.isEmpty() ? date : date + u' ' + stem;
  }
  return {.id = id, .fileName = fittedName(stem, u'.' + properties.extension)};
}

QString FileNames::conflictCopyName(QStringView name, const QDateTime &now) {
  const SplitName parts = split(name);
  return fittedName(parts.stem,
                    u" (conflict "_s +
                        DateFormatter(u"yyyy-MM-dd HHmmss"_s).format(now) +
                        u')' + parts.suffix);
}

QString FileNames::typedName(const StorageKit::FileInfo &entry,
                             QStringView typed) {
  QString name = replaceForbidden(typed);
  if (entry.isFile() && isNoteName(entry.fileName()) && !isNoteName(name)) {
    name += u'.';
    name += extensionOf(entry.fileName());
  }
  return name;
}
