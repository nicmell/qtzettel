#pragma once

#include "workspace.h"

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

// NOTE-16: the file of the open document, as the information dialog shows it.
class DocumentFile : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(QString name READ name NOTIFY changed FINAL)
  // Empty for the root of the repository.
  Q_PROPERTY(QString folder READ folder NOTIFY changed FINAL)
  // In bytes, or -1 before the read.
  Q_PROPERTY(qint64 size READ size NOTIFY changed FINAL)
  Q_PROPERTY(QDateTime modified READ modified NOTIFY changed FINAL)
  // NOTE-12: the opens of the document.
  Q_PROPERTY(int openCount READ openCount NOTIFY changed FINAL)

public:
  explicit DocumentFile(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] QString name() const;
  [[nodiscard]] QString folder() const;
  [[nodiscard]] qint64 size() const;
  [[nodiscard]] QDateTime modified() const;
  [[nodiscard]] int openCount() const;

  // Reads the file of the open document.
  Q_INVOKABLE void read();

Q_SIGNALS:
  void workspaceChanged();
  void changed();

private:
  QPointer<Workspace> m_workspace;
  QString m_path;
  qint64 m_size = -1;
  QDateTime m_modified;
  int m_openCount = 0;
  // The last read on its way. The answer of an older one changes nothing.
  int m_read = 0;
};
