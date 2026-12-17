#pragma once

#include "notesession.h"
#include "workspace.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

// Takes each link of the note of a session. A note link resolves among the
// notes of the open repository: a note opens, a heading of the note shows, a
// folder
// opens in the notes list, an outside link opens with the system, and a link
// to no note offers to make the note.
class LinkRouter : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(NoteSession *session READ session WRITE setSession NOTIFY
                 sessionChanged REQUIRED FINAL)

public:
  explicit LinkRouter(QObject *parent = nullptr);

  [[nodiscard]] NoteSession *session() const;
  void setSession(NoteSession *session);

  // Acts on `href`, a link of the rich text of the viewer.
  Q_INVOKABLE void activate(const QString &href);
  // The target of `href` that the menu of a link shows, or an empty text for
  // a link with no menu.
  Q_INVOKABLE [[nodiscard]] static QString targetOf(const QString &href);
  Q_INVOKABLE static void copyTarget(const QString &href);
  // The spoiler of `href`, or -1 for another link.
  Q_INVOKABLE [[nodiscard]] static int spoilerOf(const QString &href);
  // Q-06: makes the note `title` in the folder of the open note, and opens it.
  Q_INVOKABLE void createNote(const QString &title);

Q_SIGNALS:
  void sessionChanged();
  // LINK-06 and LINK-08: a heading of the open note to show.
  void headingRequested(const QString &heading);
  // TOC-01: a line of the open note to show.
  void lineRequested(int line);
  void footnoteRequested(int number);
  void spoilerRequested(int spoiler);
  // Q-06: a link names no note, and the note `title` can be made.
  void noteOffered(const QString &title);
  // LINK-05: a link showed a folder in the notes list, also the folder that
  // the list showed before.
  void folderShown();
  void failed(const QString &message);

private:
  // Follows the workspace of the session.
  void takeWorkspace();
  void openTarget(const QString &target);
  void openNote(const QString &path, const QString &heading);
  void openOutside(const QString &target);
  void showPendingHeading();

  // LINK-06: a heading to show when its note opens. The next open after
  // `load` takes it, and a failure drops it.
  struct PendingHeading {
    QString path;
    QString heading;
    int load = 0;
  };

  QPointer<NoteSession> m_session;
  QPointer<Workspace> m_workspace;
  std::optional<PendingHeading> m_pending;
};
