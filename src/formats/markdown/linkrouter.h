#pragma once

#include "notesession.h"
#include "workspace.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

// Takes each link of the note of a session. A link resolves among the
// documents of the open repository: a document opens, a heading of the note
// shows, a folder opens in the notes list, an outside link opens with the
// system, and a link to no note offers to make the note.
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
  void openOutside(const QString &target);
  // LINK-06: the heading of the link that opened the note, once for each open.
  void showOpenedHeading();
  void showHeading(const QString &heading);

  QPointer<NoteSession> m_session;
  QPointer<Workspace> m_workspace;
  // The open whose heading showed.
  int m_shownLoad = 0;
};
