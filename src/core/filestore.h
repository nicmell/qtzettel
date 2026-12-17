#pragma once

#include "clock.h"
#include "formatregistry.h"
#include "repository.h"

#include <StorageKit/Dir.h>
#include <StorageKit/FileInfo.h>

#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QString>
#include <QStringConverter>
#include <QStringList>
#include <QStringView>
#include <QUrl>

#include <expected>
#include <optional>
#include <variant>

enum class LineEnding {
  Lf,
  CrLf,
};

// The size, the modification time and a hash of the bytes of a note file.
struct FileStamp {
  qint64 size = 0;
  QDateTime modified;
  QByteArray hash;

  friend bool operator==(const FileStamp &, const FileStamp &) = default;
};

// What the save of a note keeps from its read.
struct NoteFile {
  FileStamp stamp;
  // The ending of the first line, which a save gives to each line.
  LineEnding lineEnding = LineEnding::Lf;
  // The encoding that the byte order mark at the start of the file names. A
  // file with no mark is UTF-8.
  std::optional<QStringConverter::Encoding> byteOrderMark = std::nullopt;
  // Q-36: false when a save of the text does not give back the bytes of the
  // file, as for a file that is not valid UTF-8, or one whose lines end in
  // different ways. Such a file opens read-only.
  bool lossless = true;
  // True when only the endings of some lines keep a save from giving back the
  // bytes.
  bool mixedLineEndings = false;
};

struct Note {
  // With LF line endings and no byte order mark. A CR that ends no line stays.
  QString text;
  NoteFile file;
};

// The file that got the text of a save, because the note changed or went away
// after the read.
struct ConflictCopy {
  QString path;
  // The stamp of the copy.
  FileStamp stamp;
};

// A note that the user asks for, with the title that the user typed.
struct NewNote {
  QString folder;
  QString title;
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
  FileStore(const QUrl &root, RepositoryProperties properties,
            const FormatRegistry &formats, Clock clock);

  // The formats of the app.
  [[nodiscard]] const FormatRegistry &formats() const;

  // The folders and files of `folder`, with no name that starts with a dot.
  [[nodiscard]] std::expected<StorageKit::FileInfoList, QString>
  list(const QString &folder) const;
  [[nodiscard]] std::expected<Note, QString> read(const QString &path) const;
  // NOTE-19 and NOTE-20: writes `text` to a conflict copy next to the note when
  // the note changed or went away after the read of `file`. `text` has the
  // line endings of Note::text.
  std::expected<std::variant<FileStamp, ConflictCopy>, QString>
  save(const QString &path, QStringView text, const NoteFile &file);
  // Writes the new note with `text`, or with the default text of the
  // repository. Returns its path.
  std::expected<QString, QString>
  createNote(const NewNote &note,
             const std::optional<QString> &text = std::nullopt);
  // Refuses a name that exists. Returns the new path.
  std::expected<QString, QString> rename(const Renaming &renaming);
  // Makes one folder. Returns its path.
  std::expected<QString, QString> makeFolder(const NewFolder &folder);
  // Copies notes and folders into `folder` of `target`, which can be this
  // store. Returns the new paths.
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
  RepositoryProperties m_properties;
  const FormatRegistry *m_formats;
  Clock m_clock;
};
