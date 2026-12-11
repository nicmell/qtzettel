#include "notestore.h"

#include "filenames.h"
#include "fileoperations.h"
#include "textvariables.h"

#include <StorageKit/File.h>

#include <QCryptographicHash>
#include <QDir>
#include <QList>
#include <QStringDecoder>

#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr QByteArrayView byteOrderMark = "\xEF\xBB\xBF";

QString parentOf(const QString &path) {
  const qsizetype slash = path.lastIndexOf(u'/');
  return slash < 0 ? QString() : path.left(slash);
}

QString nameOf(const QString &path) {
  return path.mid(path.lastIndexOf(u'/') + 1);
}

QString joined(const QString &folder, const QString &name) {
  return folder.isEmpty() ? name : folder + u'/' + name;
}

QByteArray hashOf(QByteArrayView bytes) {
  return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}

QString missingFolder(const QString &folder) {
  return NoteStore::tr("The folder \"%1\" does not exist").arg(folder);
}

std::expected<StorageKit::Dir, QString> folderAt(const StorageKit::Dir &root,
                                                 const QString &folder) {
  StorageKit::Dir dir = root;
  if (!dir.cd(folder) || !dir.exists()) {
    return std::unexpected(missingFolder(folder));
  }
  return dir;
}

std::expected<FileNames, QString> namesIn(const StorageKit::Dir &root,
                                          const QString &folder) {
  const auto dir = folderAt(root, folder);
  if (!dir) {
    return std::unexpected(dir.error());
  }
  const StorageKit::FileInfoList entries = dir->entryInfoList();
  QStringList names;
  names.reserve(entries.size());
  for (const StorageKit::FileInfo &entry : entries) {
    names.append(entry.fileName());
  }
  return FileNames(names);
}

// A free name in `names` for the note or the folder `source` of `root`.
QString takeFreeName(FileNames &names, const StorageKit::Dir &root,
                     const QString &source) {
  StorageKit::Dir folder = root;
  return folder.cd(source) ? names.takeFolderName(nameOf(source))
                           : names.takeFileName(nameOf(source));
}

Note decoded(QByteArrayView bytes, const NoteStamp &stamp) {
  const bool hasByteOrderMark = bytes.startsWith(byteOrderMark);
  if (hasByteOrderMark) {
    bytes = bytes.sliced(byteOrderMark.size());
  }
  QStringDecoder decoder(QStringDecoder::Utf8,
                         QStringDecoder::Flag::Stateless |
                             QStringDecoder::Flag::ConvertInitialBom);
  QString text = decoder.decode(bytes);
  const qsizetype newline = bytes.indexOf('\n');
  const bool crlf = newline > 0 && bytes.at(newline - 1) == '\r';
  text.replace(u"\r\n"_s, u"\n"_s);
  return {.text = text,
          .file = {.stamp = stamp,
                   .lineEnding = crlf ? LineEnding::CrLf : LineEnding::Lf,
                   .byteOrderMark = hasByteOrderMark,
                   .validUtf8 = !decoder.hasError()}};
}

QByteArray encoded(QStringView text, const NoteFile &file) {
  QString lines = text.toString();
  lines.replace(u"\r\n"_s, u"\n"_s);
  if (file.lineEnding == LineEnding::CrLf) {
    lines.replace(u'\n', u"\r\n"_s);
  }
  QByteArray bytes;
  if (file.byteOrderMark) {
    bytes = byteOrderMark.toByteArray();
  }
  bytes += lines.toUtf8();
  return bytes;
}

bool changedSince(const StorageKit::Dir &root, const QString &path,
                  const NoteStamp &stamp) {
  const StorageKit::FileInfo info = StorageKit::File(root, path).fileInfo();
  if (!info.isFile()) {
    return true;
  }
  if (info.size() == stamp.size && info.lastModified() == stamp.modified) {
    return false;
  }
  const auto bytes = readFile(root, path);
  return !bytes || hashOf(*bytes) != stamp.hash;
}

struct Transfer {
  QString source;
  QString target;
};

QStringList targetsOf(const QList<Transfer> &transfers) {
  QStringList targets;
  targets.reserve(transfers.size());
  for (const Transfer &transfer : transfers) {
    targets.append(transfer.target);
  }
  return targets;
}

// The free paths in `folder` of `targetRoot` for the notes and folders
// `sources` of `sourceRoot`.
std::expected<QList<Transfer>, QString>
transfersInto(const StorageKit::Dir &targetRoot, const QString &folder,
              const StorageKit::Dir &sourceRoot, const QStringList &sources) {
  auto names = namesIn(targetRoot, folder);
  if (!names) {
    return std::unexpected(names.error());
  }
  QList<Transfer> transfers;
  transfers.reserve(sources.size());
  for (const QString &source : sources) {
    transfers.append(
        {.source = source,
         .target = joined(folder, takeFreeName(*names, sourceRoot, source))});
  }
  return transfers;
}

// Copies notes and folders from one root to another. Each file gets fsync(),
// and the drive gets one F_FULLFSYNC after the last file.
class TreeCopy {
public:
  TreeCopy(const StorageKit::Dir &sourceRoot, StorageKit::Dir &targetRoot)
      : m_from(sourceRoot), m_to(targetRoot) {}

  // On a failure, removes the copies that it made.
  std::expected<void, QString> run(const QList<Transfer> &transfers) {
    for (const Transfer &transfer : transfers) {
      m_targets.append(transfer.target);
      if (const auto copied = copyTree(transfer); !copied) {
        undo();
        return copied;
      }
    }
    if (!m_files.isEmpty()) {
      if (const auto flushed = flushDrive(m_to, m_files.constLast().path);
          !flushed) {
        undo();
        return flushed;
      }
    }
    return {};
  }

  // Each copied file exists, with the size of its source.
  [[nodiscard]] std::expected<void, QString> verify() const {
    for (const CopiedFile &file : m_files) {
      const StorageKit::FileInfo info =
          StorageKit::File(m_to, file.path).fileInfo();
      if (!info.isFile() || info.size() != file.size) {
        return std::unexpected(
            NoteStore::tr("The copy %1 is missing or short").arg(file.path));
      }
    }
    return {};
  }

  void undo() {
    for (const QString &target : std::as_const(m_targets)) {
      // Best effort: the sources stay as they were.
      std::ignore = removeTree(m_to, target);
    }
  }

private:
  struct CopiedFile {
    QString path;
    qint64 size = 0;
  };

  std::expected<void, QString> copyTree(const Transfer &transfer) {
    QList<Transfer> pending{transfer};
    while (!pending.isEmpty()) {
      const Transfer next = pending.takeLast();
      StorageKit::Dir folder = m_from;
      if (!folder.cd(next.source)) {
        if (const auto copied = copyFile(next); !copied) {
          return copied;
        }
        continue;
      }
      if (!m_to.mkdir(next.target)) {
        return std::unexpected(
            NoteStore::tr("Could not make the folder %1").arg(next.target));
      }
      const StorageKit::FileInfoList entries = folder.entryInfoList();
      for (const StorageKit::FileInfo &entry : entries) {
        pending.append({.source = joined(next.source, entry.fileName()),
                        .target = joined(next.target, entry.fileName())});
      }
    }
    return {};
  }

  std::expected<void, QString> copyFile(const Transfer &transfer) {
    const auto bytes = readFile(m_from, transfer.source);
    if (!bytes) {
      return std::unexpected(bytes.error());
    }
    if (const auto written =
            safeWrite(m_to, transfer.target, *bytes, Sync::System);
        !written) {
      return std::unexpected(written.error());
    }
    m_files.append({.path = transfer.target, .size = bytes->size()});
    return {};
  }

  StorageKit::Dir m_from;
  StorageKit::Dir m_to;
  QStringList m_targets;
  QList<CopiedFile> m_files;
};

std::expected<QStringList, QString> moveInside(StorageKit::Dir &root,
                                               const QStringList &paths,
                                               const QString &folder) {
  auto names = namesIn(root, folder);
  if (!names) {
    return std::unexpected(names.error());
  }
  QStringList moved;
  moved.reserve(paths.size());
  for (const QString &path : paths) {
    if (parentOf(path) == folder) {
      moved.append(path);
      continue;
    }
    const QString target = joined(folder, takeFreeName(*names, root, path));
    if (!root.rename(path, target)) {
      return std::unexpected(
          NoteStore::tr("Could not move %1 to %2").arg(path, target));
    }
    moved.append(target);
  }
  return moved;
}

} // namespace

NoteStore::NoteStore(const QUrl &root, RepositoryProperties properties,
                     Clock clock)
    : m_root(root), m_properties(std::move(properties)),
      m_clock(std::move(clock)) {}

std::expected<StorageKit::FileInfoList, QString>
NoteStore::list(const QString &folder) const {
  const auto dir = folderAt(m_root, folder);
  if (!dir) {
    return std::unexpected(dir.error());
  }
  return dir->entryInfoList({}, QDir::Files | QDir::Dirs);
}

std::expected<Note, QString> NoteStore::read(const QString &path) const {
  const StorageKit::FileInfo info = StorageKit::File(m_root, path).fileInfo();
  if (!info.isFile()) {
    return std::unexpected(tr("No note at %1").arg(path));
  }
  const auto bytes = readFile(m_root, path);
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  return decoded(*bytes, {.size = info.size(),
                          .modified = info.lastModified(),
                          .hash = hashOf(*bytes)});
}

std::expected<std::variant<NoteStamp, ConflictCopy>, QString>
NoteStore::save(const QString &path, QStringView text, const NoteFile &file) {
  if (!file.validUtf8) {
    return std::unexpected(
        tr("%1 is not UTF-8 text, so it is read-only").arg(path));
  }
  const QByteArray bytes = encoded(text, file);
  if (changedSince(m_root, path, file.stamp)) {
    const QString folder = parentOf(path);
    auto names = namesIn(m_root, folder);
    if (!names) {
      return std::unexpected(names.error());
    }
    const QString copy =
        joined(folder, names->takeFileName(FileNames::conflictCopyName(
                           nameOf(path), m_clock())));
    if (const auto written = safeWrite(m_root, copy, bytes); !written) {
      return std::unexpected(written.error());
    }
    return ConflictCopy{.path = copy};
  }
  const auto modified = safeWrite(m_root, path, bytes);
  if (!modified) {
    return std::unexpected(modified.error());
  }
  return NoteStamp{
      .size = bytes.size(), .modified = *modified, .hash = hashOf(bytes)};
}

std::expected<QString, QString> NoteStore::createNote(const NewNote &note) {
  if (note.title.trimmed().isEmpty() && m_properties.dateFormat.isEmpty()) {
    return std::unexpected(tr("A new note needs a title"));
  }
  auto names = namesIn(m_root, note.folder);
  if (!names) {
    return std::unexpected(names.error());
  }
  const QDateTime now = m_clock();
  const NewNoteName name =
      FileNames::newNoteName(note.title, m_properties, now);
  QString path = joined(note.folder, names->takeFileName(name.fileName));
  const QString text =
      replaceVariables(m_properties.defaultText, {.title = note.title,
                                                  .id = name.id,
                                                  .fileName = nameOf(path),
                                                  .now = now});
  if (const auto written = safeWrite(m_root, path, text.toUtf8()); !written) {
    return std::unexpected(written.error());
  }
  return path;
}

std::expected<QString, QString> NoteStore::rename(const Renaming &renaming) {
  const StorageKit::FileInfo entry =
      StorageKit::File(m_root, renaming.path).fileInfo();
  if (!entry.exists()) {
    return std::unexpected(tr("No note or folder at %1").arg(renaming.path));
  }
  if (renaming.newName.trimmed().isEmpty()) {
    return std::unexpected(
        tr("The new name of %1 is empty").arg(renaming.path));
  }
  const QString newName = FileNames::typedName(entry, renaming.newName);
  const QString folder = parentOf(renaming.path);
  const auto names = namesIn(m_root, folder);
  if (!names) {
    return std::unexpected(names.error());
  }
  if (!FileNames({entry.fileName()}).contains(newName) &&
      names->contains(newName)) {
    return std::unexpected(
        tr("The folder holds a note or a folder named \"%1\"").arg(newName));
  }
  QString renamed = joined(folder, newName);
  if (!m_root.rename(renaming.path, renamed)) {
    return std::unexpected(tr("Could not rename %1").arg(renaming.path));
  }
  return renamed;
}

std::expected<QString, QString> NoteStore::makeFolder(const NewFolder &folder) {
  if (folder.name.trimmed().isEmpty()) {
    return std::unexpected(tr("A new folder needs a name"));
  }
  const QString name = FileNames::replaceForbidden(folder.name);
  const auto names = namesIn(m_root, folder.parent);
  if (!names) {
    return std::unexpected(names.error());
  }
  if (names->contains(name)) {
    return std::unexpected(
        tr("The folder holds a note or a folder named \"%1\"").arg(name));
  }
  QString path = joined(folder.parent, name);
  if (!m_root.mkdir(path)) {
    return std::unexpected(tr("Could not make the folder %1").arg(path));
  }
  return path;
}

std::expected<QStringList, QString> NoteStore::copy(const QStringList &paths,
                                                    NoteStore &target,
                                                    const QString &folder) {
  const auto transfers = transfersInto(target.m_root, folder, m_root, paths);
  if (!transfers) {
    return std::unexpected(transfers.error());
  }
  TreeCopy tree(m_root, target.m_root);
  if (const auto copied = tree.run(*transfers); !copied) {
    return std::unexpected(copied.error());
  }
  return targetsOf(*transfers);
}

std::expected<QStringList, QString> NoteStore::move(const QStringList &paths,
                                                    NoteStore &target,
                                                    const QString &folder) {
  if (m_root.rootUrl().matches(target.m_root.rootUrl(),
                               QUrl::StripTrailingSlash)) {
    return moveInside(m_root, paths, folder);
  }
  const auto transfers = transfersInto(target.m_root, folder, m_root, paths);
  if (!transfers) {
    return std::unexpected(transfers.error());
  }
  TreeCopy tree(m_root, target.m_root);
  if (const auto copied = tree.run(*transfers); !copied) {
    return std::unexpected(copied.error());
  }
  if (const auto verified = tree.verify(); !verified) {
    tree.undo();
    return std::unexpected(verified.error());
  }
  for (const Transfer &transfer : *transfers) {
    if (const auto removed = ::removeTree(m_root, transfer.source); !removed) {
      return std::unexpected(
          tr("%1 has a copy at %2, but could not be removed: %3")
              .arg(transfer.source, transfer.target, removed.error()));
    }
  }
  return targetsOf(*transfers);
}

std::expected<void, QString> NoteStore::removeTree(const QString &path) {
  return ::removeTree(m_root, path);
}
