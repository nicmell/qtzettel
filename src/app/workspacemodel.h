#pragma once

#include "workspace.h"

#include <QAbstractListModel>
#include <QFlags>
#include <QObject>
#include <QPointer>
#include <QtQmlIntegration/qqmlintegration.h>

// A list model that reads the open repository of a workspace. It loads again
// when the workspace changes and on each signal of the workspace that it
// names.
class WorkspaceModel : public QAbstractListModel {
  Q_OBJECT
  QML_ANONYMOUS
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)

public:
  // The signals of the workspace that start a load.
  enum class Reload {
    Repository = 0x1,
    Folder = 0x2,
    Notes = 0x4,
    Note = 0x8,
    Bin = 0x10,
  };
  Q_DECLARE_FLAGS(Reloads, Reload)

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);

Q_SIGNALS:
  void workspaceChanged();

protected:
  WorkspaceModel(QObject *parent, Reloads reloads);

  // The number of a new load. It drops the answers of the loads before it.
  int startLoad();
  [[nodiscard]] bool isLatest(int load) const;

private:
  virtual void load();

  QPointer<Workspace> m_workspace;
  Reloads m_reloads;
  int m_load = 0;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(WorkspaceModel::Reloads)
