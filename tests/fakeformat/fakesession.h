#pragma once

#include "documentsaver.h"
#include "workspace.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

// The open file of the format "fake" as its text, which a DocumentSaver
// saves.
class FakeSession : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged FINAL)

public:
  explicit FakeSession(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] QString text() const;
  void setText(const QString &text);

Q_SIGNALS:
  void workspaceChanged();
  void textChanged();
  void failed(const QString &message);
  void notified(const QString &message);

private:
  void documentChanged();

  QPointer<Workspace> m_workspace;
  DocumentSaver m_saver;
  QString m_text;
  int m_read = 0;
};
