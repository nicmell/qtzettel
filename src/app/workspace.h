#pragma once

#include "apppaths.h"
#include "clock.h"
#include "frontmatter.h"
#include "localstate.h"
#include "noteindex.h"
#include "notestore.h"
#include "recyclebin.h"
#include "repository.h"

#include <QDateTime>
#include <QFuture>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QUrl>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>
#include <memory>

struct WorkerState;

// A folder, or a file that is not a note, in a folder of a repository.
struct FolderEntry {
  QString path;
  QString name;
  QDateTime modified;
};

// The folders, the notes and the other files of one folder. Each list is in
// the order of the notes list.
struct FolderContent {
  QList<FolderEntry> folders;
  QList<IndexedNote> notes;
  QList<FolderEntry> files;
};

// A note as the note pane shows it.
struct NoteContent {
  QString path;
  QString title;
  QString text;
};

// NAV-04 and NAV-14: notes and folders of the open repository that go to a
// folder of a repository.
struct Transfer {
  enum class Mode {
    Copy,
    Move,
  };

  QStringList paths;
  QUuid repository;
  QString folder;
  Mode mode = Mode::Copy;
};

// What an action changed in the open repository.
struct NotesChange {
  // A new note to open.
  QString created;
  QList<PathChange> moved;
  // Paths that are no longer in the repository.
  QStringList removed;
};

// A repository that opened, and the list of all repositories.
struct OpenedRepository {
  Repository repository;
  QList<Repository> repositories;
};

// The open repository with its current folder, and the open note. All file and
// database work runs in order on one worker thread, which makes, uses and
// destroys the registry, the store, the index, the local state and the bin.
// Each change of the notes updates the store, the index and the local state
// together.
class Workspace : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("main.cpp makes the workspace")
  Q_PROPERTY(QString repositoryId READ repositoryId WRITE setRepositoryId NOTIFY
                 repositoryChanged FINAL)
  Q_PROPERTY(QString repositoryTitle READ repositoryTitle NOTIFY
                 repositoryChanged FINAL)
  Q_PROPERTY(int binExpiryDays READ binExpiryDays WRITE setBinExpiryDays NOTIFY
                 repositoryChanged FINAL)
  Q_PROPERTY(int maxBinExpiryDays READ maxBinExpiryDays CONSTANT FINAL)
  Q_PROPERTY(
      QString folder READ folder WRITE setFolder NOTIFY folderChanged FINAL)
  Q_PROPERTY(
      QString notePath READ notePath WRITE setNotePath NOTIFY noteChanged FINAL)
  Q_PROPERTY(QString noteTitle READ noteTitle NOTIFY noteChanged FINAL)
  Q_PROPERTY(QString noteText READ noteText NOTIFY noteChanged FINAL)

public:
  // Opens a repository of `dataFolder`: the start repository, or else the
  // first one. Makes the first repository when the folder has none.
  Workspace(const QString &dataFolder, Clock clock, QObject *parent = nullptr);
  ~Workspace() override;
  Q_DISABLE_COPY_MOVE(Workspace)

  // Empty while no repository is open. A new ID opens that repository at its
  // root, with no note open.
  [[nodiscard]] QString repositoryId() const;
  void setRepositoryId(const QString &id);
  [[nodiscard]] QString repositoryTitle() const;
  // BIN-02, for the open repository.
  [[nodiscard]] int binExpiryDays() const;
  void setBinExpiryDays(int days);
  [[nodiscard]] static int maxBinExpiryDays();
  [[nodiscard]] const QList<Repository> &repositories() const;
  // Relative to the root of the repository, and empty for the root.
  [[nodiscard]] QString folder() const;
  void setFolder(const QString &folder);
  // Empty while no note is open. The new note shows when its read ends, and an
  // empty path closes the note.
  [[nodiscard]] QString notePath() const;
  void setNotePath(const QString &path);
  [[nodiscard]] QString noteTitle() const;
  [[nodiscard]] QString noteText() const;

  // The file at `path` of the open repository.
  [[nodiscard]] QUrl fileUrl(const QString &path) const;
  // The file name of a new note with `title` in the open repository, before
  // the number that makes it free in its folder.
  [[nodiscard]] QString newNoteName(const QString &title) const;

  // NAV-12: reads the files of the repository again.
  void refresh();
  // NOTE-04: makes a note in the current folder, and opens it.
  void createNote(const QString &title);
  // A note named after the clock, in the date format of the repository or in
  // yyyyMMddHHmmss.
  void createFleetingNote();
  void makeFolder(const QString &name);
  void rename(const Renaming &renaming);
  // NAV-15
  void moveToBin(const QStringList &paths);
  // NAV-16: changes the line of one key of each note.
  void changeFrontmatter(const QStringList &paths,
                         const FrontmatterChange &change);
  void transfer(const Transfer &transfer);
  void restore(QUuid item);
  void deleteForever(QUuid item);

  [[nodiscard]] QFuture<std::expected<FolderContent, QString>>
  listFolder(const QString &folder, NoteOrder order);
  [[nodiscard]] QFuture<std::expected<QList<BinItem>, QString>> binItems();
  // Each folder of `repository`, with the root as an empty path.
  [[nodiscard]] QFuture<std::expected<QStringList, QString>>
  foldersOf(QUuid repository);

Q_SIGNALS:
  void repositoryChanged();
  void repositoriesChanged();
  void folderChanged();
  void noteChanged();
  // The notes or the folders of the open repository changed.
  void notesChanged();
  void binChanged();
  void failed(const QString &message);

private:
  void start();
  void showNote(const NoteContent &note);
  void reloadNote(const QString &path);
  void finish(const std::expected<NotesChange, QString> &change);
  void showRepository(const OpenedRepository &opened);

  AppPaths m_paths;
  Clock m_clock;
  // Only the tasks of m_pool use it.
  std::unique_ptr<WorkerState> m_state;
  QThreadPool m_pool;
  QList<Repository> m_repositories;
  Repository m_repository;
  QString m_folder;
  NoteContent m_note;
};
