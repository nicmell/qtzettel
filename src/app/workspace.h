#pragma once

#include "apppaths.h"
#include "clock.h"
#include "noteindex.h"
#include "repository.h"

#include <QDateTime>
#include <QFuture>
#include <QList>
#include <QObject>
#include <QString>
#include <QThreadPool>
#include <QUrl>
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

// The open repository with its current folder, and the open note. All file and
// database work runs in order on one worker thread, which makes, uses and
// destroys the registry, the store, the index, the local state and the bin.
class Workspace : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("main.cpp makes the workspace")
  Q_PROPERTY(
      QString repositoryId READ repositoryId NOTIFY repositoryChanged FINAL)
  Q_PROPERTY(QString repositoryTitle READ repositoryTitle NOTIFY
                 repositoryChanged FINAL)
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

  // Empty while no repository is open.
  [[nodiscard]] QString repositoryId() const;
  [[nodiscard]] QString repositoryTitle() const;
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
  // NAV-12: reads the files of the repository again.
  void refresh();

  [[nodiscard]] QFuture<std::expected<FolderContent, QString>>
  listFolder(const QString &folder, NoteOrder order);

Q_SIGNALS:
  void repositoryChanged();
  void folderChanged();
  void noteChanged();
  // The notes or the folders of the open repository changed.
  void notesChanged();
  void failed(const QString &message);

private:
  void start();
  void showNote(const NoteContent &note);

  AppPaths m_paths;
  // Only the tasks of m_pool use it.
  std::unique_ptr<WorkerState> m_state;
  QThreadPool m_pool;
  Repository m_repository;
  QString m_folder;
  NoteContent m_note;
};
