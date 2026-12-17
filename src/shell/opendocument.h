#pragma once

#include "formatviews.h"
#include "workspace.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

// The open document of a workspace, with the view of its format and the
// actions that each document has.
class OpenDocument : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(FormatViews *formats READ formats WRITE setFormats NOTIFY
                 formatsChanged REQUIRED FINAL)
  // The view of the format that the pane shows: the format of the open
  // document, or the note format while no document with a view is open. Empty
  // when that format has no view.
  Q_PROPERTY(QUrl view READ view NOTIFY viewChanged FINAL)
  // The tabs of the right panel for that view.
  Q_PROPERTY(QList<FormatPanel> panels READ panels NOTIFY viewChanged FINAL)
  // The name that a rename starts from: the file name without its extension.
  Q_PROPERTY(QString editableName READ editableName NOTIFY changed FINAL)

public:
  explicit OpenDocument(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] FormatViews *formats() const;
  void setFormats(FormatViews *formats);
  [[nodiscard]] QUrl view() const;
  [[nodiscard]] QList<FormatPanel> panels() const;
  [[nodiscard]] QString editableName() const;

  // NOTE-17: `newName` as the user typed it.
  Q_INVOKABLE void rename(const QString &newName);
  Q_INVOKABLE void moveToBin();
  // D2: opens the folder of the document in the file manager of the system.
  Q_INVOKABLE void showInFolder();
  // EDIT-04: a close of the window. The view saves now.
  Q_INVOKABLE void leave();

Q_SIGNALS:
  void workspaceChanged();
  void formatsChanged();
  void viewChanged();
  void changed();
  void failed(const QString &message);

private:
  void documentChanged();
  // Opens a document of a format with no view in the app of the system, and
  // closes it.
  void openOutside(const QString &path);
  void updateView();

  QPointer<Workspace> m_workspace;
  QPointer<FormatViews> m_formats;
  FormatView m_view;
};
