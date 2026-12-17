#include "filestore.h"

#include "filenames.h"
#include "fileoperations.h"
#include "textvariables.h"

#include <StorageKit/File.h>

#include <QCryptographicHash>
#include <QDir>
#include <QList>
#include <QStringDecoder>
#include <QStringEncoder>

#include <ranges>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

QByteArray hashOf(QByteArrayView bytes) {
  return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}

// `text` in the encoding of `byteOrderMark`, after that mark. With no mark,
// UTF-8.
QByteArray encodedAs(QString text,
                     std::optional<QStringConverter::Encoding> byteOrderMark) {
  if (byteOrderMark) {
    text.prepend(QChar(QChar::ByteOrderMark));
  }
  QStringEncoder encoder(byteOrderMark.value_or(QStringConverter::Utf8));
  return encoder.encode(text);
}

QByteArray encoded(QStringView text, const NoteFile &file) {
  QString lines = text.toString();
  if (file.lineEnding == LineEnding::CrLf) {
    lines.replace(u'\n', u"\r\n"_s);
  }
  return encodedAs(std::move(lines), file.byteOrderMark);
}

Note decoded(QByteArrayView bytes, const FileStamp &stamp) {
  const std::optional<QStringConverter::Encoding> byteOrderMark =
      QStringConverter::encodingForData(bytes);
  QStringDecoder decoder(byteOrderMark.value_or(QStringConverter::Utf8),
                         QStringDecoder::Flag::Stateless);
  const QString raw = decoder.decode(bytes);
  const qsizetype newline = raw.indexOf(u'\n');
  const bool crlf = newline > 0 && raw.at(newline - 1) == u'\r';
  QString text = raw;
  text.replace(u"\r\n"_s, u"\n"_s);
  NoteFile file{.stamp = stamp,
                .lineEnding = crlf ? LineEnding::CrLf : LineEnding::Lf,
                .byteOrderMark = byteOrderMark,
                .lossless = true,
                .mixedLineEndings = false};
  // A save gives each line the ending of the first one.
  file.lossless = encoded(text, file) == bytes;
  file.mixedLineEndings =
      !file.lossless && encodedAs(raw, byteOrderMark) == bytes;
  return {.text = text, .file = file};
}

bool changedSince(const StorageKit::Dir &root, const QString &path,
                  const FileStamp &stamp) {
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
  auto names = FileNames::inFolder(targetRoot, folder);
  if (!names) {
    return std::unexpected(names.error());
  }
  QList<Transfer> transfers;
  transfers.reserve(sources.size());
  for (const QString &source : sources) {
    transfers.append(
        {.source = source,
         .target = pathIn(
             folder, names->takeFreeName(
                         StorageKit::File(sourceRoot, source).fileInfo()))});
  }
  return transfers;
}

struct CopyRoots {
  StorageKit::Dir source;
  StorageKit::Dir target;
};

// Copies notes and folders from one root to another.
class TreeCopy {
public:
  explicit TreeCopy(const CopyRoots &roots)
      : m_from(roots.source), m_to(roots.target) {}

  // On a failure, removes what it made.
  std::expected<void, QString> run(const QList<Transfer> &transfers) {
    for (const Transfer &transfer : transfers) {
      if (const auto copied = copyTree(transfer); !copied) {
        undo();
        return std::unexpected(copied.error());
      }
    }
    if (!m_files.isEmpty()) {
      if (const auto flushed = flushDrive(m_to, m_files.constLast().target);
          !flushed) {
        undo();
        return std::unexpected(flushed.error());
      }
    }
    return {};
  }

  // Each copied file exists, with the size of its source.
  [[nodiscard]] std::expected<void, QString> verify() const {
    for (const CopiedFile &file : m_files) {
      const StorageKit::FileInfo info =
          StorageKit::File(m_to, file.target).fileInfo();
      if (!info.isFile() || info.size() != file.sourceSize) {
        return std::unexpected(
            FileStore::tr("The copy %1 is missing or short").arg(file.target));
      }
    }
    return {};
  }

  // Removes each source file that has the size and the time of its copy, and
  // then each source folder that is empty. Returns the paths that stay.
  QStringList removeSources() {
    QStringList kept;
    kept.reserve(m_files.size() + m_folders.size());
    for (const CopiedFile &file : std::as_const(m_files)) {
      const StorageKit::FileInfo now =
          StorageKit::File(m_from, file.source).fileInfo();
      const bool unchanged = now.size() == file.sourceSize &&
                             now.lastModified() == file.sourceModified;
      if (now.exists() && (!unchanged || !m_from.remove(file.source))) {
        kept.append(file.source);
      }
    }
    for (const Transfer &folder :
         std::views::reverse(std::as_const(m_folders))) {
      if (!m_from.rmdir(folder.source)) {
        kept.append(folder.source);
      }
    }
    return kept;
  }

  void undo() {
    // Best effort: the sources stay as they were.
    for (const CopiedFile &file : std::as_const(m_files)) {
      m_to.remove(file.target);
    }
    for (const Transfer &folder :
         std::views::reverse(std::as_const(m_folders))) {
      m_to.rmdir(folder.target);
    }
  }

private:
  struct CopiedFile {
    QString source;
    QString target;
    qint64 sourceSize = 0;
    QDateTime sourceModified;
  };

  std::expected<void, QString> copyTree(const Transfer &transfer) {
    QList<Transfer> pending{transfer};
    while (!pending.isEmpty()) {
      const Transfer next = pending.takeLast();
      const StorageKit::FileInfo entry =
          StorageKit::File(m_from, next.source).fileInfo();
      if (!entry.isDir()) {
        if (const auto copied = copyFile(next, entry); !copied) {
          return std::unexpected(copied.error());
        }
        continue;
      }
      const auto children = copyFolder(next, entry);
      if (!children) {
        return std::unexpected(children.error());
      }
      pending.append(*children);
    }
    return {};
  }

  // Makes the folder of `transfer`. Returns the transfers of its content.
  std::expected<QList<Transfer>, QString>
  copyFolder(const Transfer &transfer, const StorageKit::FileInfo &entry) {
    StorageKit::Dir folder = m_from;
    if (!entry.isReadable() || !folder.cd(transfer.source)) {
      return std::unexpected(
          FileStore::tr("Could not read the folder %1").arg(transfer.source));
    }
    if (!m_to.mkdir(transfer.target)) {
      return std::unexpected(
          FileStore::tr("Could not make the folder %1").arg(transfer.target));
    }
    m_folders.append(transfer);
    const StorageKit::FileInfoList entries = folder.entryInfoList();
    QList<Transfer> children;
    children.reserve(entries.size());
    for (const StorageKit::FileInfo &child : entries) {
      children.append({.source = pathIn(transfer.source, child.fileName()),
                       .target = pathIn(transfer.target, child.fileName())});
    }
    return children;
  }

  std::expected<void, QString> copyFile(const Transfer &transfer,
                                        const StorageKit::FileInfo &entry) {
    const auto bytes = readFile(m_from, transfer.source);
    if (!bytes) {
      return std::unexpected(bytes.error());
    }
    if (const auto written =
            safeWrite(m_to, transfer.target, *bytes, Sync::System);
        !written) {
      return std::unexpected(written.error());
    }
    m_files.append({.source = transfer.source,
                    .target = transfer.target,
                    .sourceSize = entry.size(),
                    .sourceModified = entry.lastModified()});
    return {};
  }

  StorageKit::Dir m_from;
  StorageKit::Dir m_to;
  QList<CopiedFile> m_files;
  // Each folder that the copy made, parents before their content.
  QList<Transfer> m_folders;
};

std::expected<QStringList, QString> moveInside(StorageKit::Dir &root,
                                               const QStringList &paths,
                                               const QString &folder) {
  auto names = FileNames::inFolder(root, folder);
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
    const QString target = pathIn(
        folder, names->takeFreeName(StorageKit::File(root, path).fileInfo()));
    if (!root.rename(path, target)) {
      return std::unexpected(
          FileStore::tr("Could not move %1 to %2").arg(path, target));
    }
    moved.append(target);
  }
  return moved;
}

bool shareRoot(const StorageKit::Dir &left, const StorageKit::Dir &right) {
  return left.rootUrl().matches(right.rootUrl(), QUrl::StripTrailingSlash);
}

// A copy of a folder into itself goes down until the paths get too long, and
// it fills the disk first.
std::expected<void, QString> checkTarget(const QStringList &paths,
                                         const QString &folder) {
  for (const QString &path : paths) {
    if (isWithin(folder, path)) {
      return std::unexpected(
          FileStore::tr("%1 cannot go into itself or into a folder inside it")
              .arg(path));
    }
  }
  return {};
}

} // namespace

FileStore::FileStore(const QUrl &root, RepositoryProperties properties,
                     const FormatRegistry &formats, Clock clock)
    : m_root(root), m_properties(std::move(properties)), m_formats(&formats),
      m_clock(std::move(clock)) {}

const FormatRegistry &FileStore::formats() const { return *m_formats; }

std::expected<StorageKit::FileInfoList, QString>
FileStore::list(const QString &folder) const {
  StorageKit::Dir dir = m_root;
  if (!dir.cd(folder) || !dir.exists()) {
    return std::unexpected(tr("The folder \"%1\" does not exist").arg(folder));
  }
  return dir.entryInfoList({}, QDir::Files | QDir::Dirs);
}

std::expected<Note, QString> FileStore::read(const QString &path) const {
  const StorageKit::FileInfo info = StorageKit::File(m_root, path).fileInfo();
  if (!info.isFile()) {
    return std::unexpected(tr("No note at %1").arg(path));
  }
  const auto bytes = readFile(m_root, path);
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  return decoded(*bytes, {.size = bytes->size(),
                          .modified = info.lastModified(),
                          .hash = hashOf(*bytes)});
}

std::expected<std::variant<FileStamp, ConflictCopy>, QString>
FileStore::save(const QString &path, QStringView text, const NoteFile &file) {
  if (!file.lossless) {
    return std::unexpected(
        file.mixedLineEndings
            ? tr("%1 ends its lines in different ways, so it is read-only")
                  .arg(path)
            : tr("%1 is not valid text, so it is read-only").arg(path));
  }
  const QByteArray bytes = encoded(text, file);
  if (changedSince(m_root, path, file.stamp)) {
    const QString folder = parentOf(path);
    if (const auto made = makeFolders(m_root, folder); !made) {
      return std::unexpected(made.error());
    }
    auto names = FileNames::inFolder(m_root, folder);
    if (!names) {
      return std::unexpected(names.error());
    }
    const QString copy =
        pathIn(folder, names->takeFileName(FileNames::conflictCopyName(
                           nameOf(path), m_clock())));
    const auto written = safeWrite(m_root, copy, bytes);
    if (!written) {
      return std::unexpected(written.error());
    }
    return ConflictCopy{.path = copy,
                        .stamp = {.size = bytes.size(),
                                  .modified = *written,
                                  .hash = hashOf(bytes)}};
  }
  const auto modified = safeWrite(m_root, path, bytes);
  if (!modified) {
    return std::unexpected(modified.error());
  }
  return FileStamp{
      .size = bytes.size(), .modified = *modified, .hash = hashOf(bytes)};
}

std::expected<QString, QString>
FileStore::createNote(const NewNote &note, const std::optional<QString> &text) {
  if (note.title.trimmed().isEmpty() && m_properties.dateFormat.isEmpty()) {
    return std::unexpected(tr("A new note needs a title"));
  }
  auto names = FileNames::inFolder(m_root, note.folder);
  if (!names) {
    return std::unexpected(names.error());
  }
  const QDateTime now = m_clock();
  const NewNoteName name =
      FileNames::newNoteName(note.title, m_properties, now);
  QString path = pathIn(note.folder, names->takeFileName(name.fileName));
  const QString content = text ? *text
                               : replaceVariables(m_properties.defaultText,
                                                  {.title = note.title,
                                                   .id = name.id,
                                                   .fileName = nameOf(path),
                                                   .now = now});
  if (const auto written = safeWrite(m_root, path, content.toUtf8());
      !written) {
    return std::unexpected(written.error());
  }
  return path;
}

std::expected<QString, QString> FileStore::rename(const Renaming &renaming) {
  const StorageKit::FileInfo entry =
      StorageKit::File(m_root, renaming.path).fileInfo();
  if (!entry.exists()) {
    return std::unexpected(tr("No note or folder at %1").arg(renaming.path));
  }
  if (renaming.newName.trimmed().isEmpty()) {
    return std::unexpected(
        tr("The new name of %1 is empty").arg(renaming.path));
  }
  const QString newName =
      FileNames::typedName(entry, renaming.newName, *m_formats);
  const QString folder = parentOf(renaming.path);
  const auto names = FileNames::inFolder(m_root, folder);
  if (!names) {
    return std::unexpected(names.error());
  }
  if (!FileNames({entry.fileName()}).contains(newName) &&
      names->contains(newName)) {
    return std::unexpected(
        tr("The folder holds a note or a folder named \"%1\"").arg(newName));
  }
  // Unlike Dir::rename(), it refuses a name that another entry has, also on
  // a volume that tells letter case apart.
  StorageKit::File file(m_root, renaming.path);
  if (!file.rename(newName)) {
    return std::unexpected(tr("Could not rename %1").arg(renaming.path));
  }
  return pathIn(folder, newName);
}

std::expected<QString, QString> FileStore::makeFolder(const NewFolder &folder) {
  if (folder.name.trimmed().isEmpty()) {
    return std::unexpected(tr("A new folder needs a name"));
  }
  const QString name = FileNames::replaceForbidden(folder.name);
  const auto names = FileNames::inFolder(m_root, folder.parent);
  if (!names) {
    return std::unexpected(names.error());
  }
  if (names->contains(name)) {
    return std::unexpected(
        tr("The folder holds a note or a folder named \"%1\"").arg(name));
  }
  QString path = pathIn(folder.parent, name);
  if (!m_root.mkdir(path)) {
    return std::unexpected(tr("Could not make the folder %1").arg(path));
  }
  return path;
}

std::expected<QStringList, QString>
FileStore::copy(const QStringList &paths, FileStore &target,
                const QString &folder) const {
  if (shareRoot(m_root, target.m_root)) {
    if (const auto checked = checkTarget(paths, folder); !checked) {
      return std::unexpected(checked.error());
    }
  }
  const auto transfers = transfersInto(target.m_root, folder, m_root, paths);
  if (!transfers) {
    return std::unexpected(transfers.error());
  }
  TreeCopy tree({.source = m_root, .target = target.m_root});
  if (const auto copied = tree.run(*transfers); !copied) {
    return std::unexpected(copied.error());
  }
  return targetsOf(*transfers);
}

std::expected<QStringList, QString> FileStore::move(const QStringList &paths,
                                                    FileStore &target,
                                                    const QString &folder) {
  if (shareRoot(m_root, target.m_root)) {
    if (const auto checked = checkTarget(paths, folder); !checked) {
      return std::unexpected(checked.error());
    }
    return moveInside(m_root, paths, folder);
  }
  const auto transfers = transfersInto(target.m_root, folder, m_root, paths);
  if (!transfers) {
    return std::unexpected(transfers.error());
  }
  TreeCopy tree({.source = m_root, .target = target.m_root});
  if (const auto copied = tree.run(*transfers); !copied) {
    return std::unexpected(copied.error());
  }
  if (const auto verified = tree.verify(); !verified) {
    tree.undo();
    return std::unexpected(verified.error());
  }
  if (const QStringList kept = tree.removeSources(); !kept.isEmpty()) {
    return std::unexpected(
        tr("The move copied everything, but these changed or could not be "
           "removed, so they stay: %1")
            .arg(kept.join(u", "_s)));
  }
  return targetsOf(*transfers);
}

std::expected<void, QString> FileStore::removeTree(const QString &path) {
  return ::removeTree(m_root, path);
}
