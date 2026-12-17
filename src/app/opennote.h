#pragma once

#include "notesession.h"
#include "workspace.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

// NOTE-16: the note of a session, with its counts, its ID and its tags, and the
// actions on it.
class OpenNote : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(NoteSession *session READ session WRITE setSession NOTIFY
                 sessionChanged REQUIRED FINAL)
  Q_PROPERTY(QString path READ path NOTIFY changed FINAL)
  // NOTE-18
  Q_PROPERTY(QString noteId READ noteId NOTIFY changed FINAL)
  Q_PROPERTY(int words READ words NOTIFY changed FINAL)
  Q_PROPERTY(int characters READ characters NOTIFY changed FINAL)
  Q_PROPERTY(int readingMinutes READ readingMinutes NOTIFY changed FINAL)
  // Q-16: the tags of the note, each in the form that the note writes first.
  Q_PROPERTY(QStringList tags READ tags NOTIFY changed FINAL)
  // The name that a rename starts from: the file name without its extension.
  Q_PROPERTY(QString editableName READ editableName NOTIFY changed FINAL)

public:
  explicit OpenNote(QObject *parent = nullptr);

  [[nodiscard]] NoteSession *session() const;
  void setSession(NoteSession *session);
  [[nodiscard]] QString path() const;
  [[nodiscard]] QString noteId() const;
  [[nodiscard]] int words() const;
  [[nodiscard]] int characters() const;
  [[nodiscard]] int readingMinutes() const;
  [[nodiscard]] QStringList tags() const;
  [[nodiscard]] QString editableName() const;

  // NOTE-17: `newName` as the user typed it.
  Q_INVOKABLE void rename(const QString &newName);
  Q_INVOKABLE void moveToBin();
  // D2: opens the folder of the note in the file manager of the system.
  Q_INVOKABLE void showInFolder();
  // TAG-09 and NAV-31: SearchController answers it.
  Q_INVOKABLE void searchTag(const QString &tag);

Q_SIGNALS:
  void sessionChanged();
  void changed();
  void failed(const QString &message);

private:
  // The metadata of the note, or empty metadata.
  [[nodiscard]] const NoteMetadata &metadata() const;
  [[nodiscard]] Workspace *workspace() const;

  QPointer<NoteSession> m_session;
};
