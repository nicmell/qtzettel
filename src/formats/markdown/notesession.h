#pragma once

#include "documentsaver.h"
#include "filestore.h"
#include "linkresolver.h"
#include "notemetadata.h"
#include "textfile.h"
#include "workspace.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// The read of a note: how its bytes give its text, and the stamp that a save
// checks.
struct NoteFile : TextFile {
  FileStamp stamp;
};

// EDIT-02: what edit mode keeps of a note between two opens.
struct EditorState {
  // The position of the cursor in the text, in UTF-16 units.
  int cursor = 0;
  bool locked = false;
};

// A note as the views show it.
struct NoteContent {
  QString path;
  QString text;
  // The read of the file, with the stamp that a save checks.
  NoteFile file;
  QByteArray bytes;
  NoteMetadata metadata;
  // NOTE-12: the opens of the note, with this one.
  int openCount = 0;
  // The notes that a link of the note can name, at the read.
  LinkResolver links{QList<LinkableDocument>()};
  // VIEW-14: each image source of the note with no URI scheme, and the path of
  // its file in the repository, or an empty path for a missing file.
  QHash<QString, QString> images;
  // EDIT-02: what edit mode kept of the note.
  EditorState editor;
};

// The open note of a workspace, as its views show it. After each
// documentChanged it reads the note with Workspace::work(), and keeps the
// read before until that read ends. Its errors go to Workspace::failed.
class NoteSession : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)

public:
  explicit NoteSession(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  // Workspace::documentLoad() of the read, or -1 before the first one.
  [[nodiscard]] int load() const;
  [[nodiscard]] QUuid repository() const;
  [[nodiscard]] QString path() const;
  [[nodiscard]] QString text() const;
  [[nodiscard]] const NoteContent &note() const;
  // The writes of the load of the note, which its saver shares.
  [[nodiscard]] std::shared_ptr<SaveChain> chain() const;

  // EDIT-02: keeps the state of the note at `path` of the open repository.
  void setEditorState(const QString &path, EditorState state);
  // VIEW-02: turns the task mark on `line` of the read that the views show,
  // and saves the note. A note that another app changed after that read keeps
  // the change, and the turn goes to a conflict copy. A note that the app
  // changed after it keeps the change too, and the tap fails.
  void toggleTask(int line);

Q_SIGNALS:
  void workspaceChanged();
  // After a read of the note ends, and when the workspace closes it.
  void noteChanged();

private:
  void documentChanged();
  void read(int load, const QString &path);
  void fail(const QString &message);

  QPointer<Workspace> m_workspace;
  int m_load = -1;
  QUuid m_repository;
  NoteContent m_note;
  std::shared_ptr<SaveChain> m_chain = std::make_shared<SaveChain>();
  // The last read on its way. The answer of an older one changes nothing.
  int m_read = 0;
};
