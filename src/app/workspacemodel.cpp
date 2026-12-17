#include "workspacemodel.h"

WorkspaceModel::WorkspaceModel(QObject *parent, Reloads reloads)
    : QAbstractListModel(parent), m_reloads(reloads) {}

Workspace *WorkspaceModel::workspace() const { return m_workspace; }

void WorkspaceModel::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    if (m_reloads.testFlag(Reload::Repository)) {
      connect(m_workspace, &Workspace::repositoryChanged, this,
              &WorkspaceModel::load);
    }
    if (m_reloads.testFlag(Reload::Folder)) {
      connect(m_workspace, &Workspace::folderChanged, this,
              &WorkspaceModel::load);
    }
    if (m_reloads.testFlag(Reload::Notes)) {
      connect(m_workspace, &Workspace::documentsChanged, this,
              &WorkspaceModel::load);
    }
    if (m_reloads.testFlag(Reload::Note)) {
      connect(m_workspace, &Workspace::documentChanged, this,
              &WorkspaceModel::load);
    }
    if (m_reloads.testFlag(Reload::Bin)) {
      connect(m_workspace, &Workspace::binChanged, this, &WorkspaceModel::load);
    }
  }
  Q_EMIT workspaceChanged();
  load();
}

int WorkspaceModel::startLoad() { return ++m_load; }

bool WorkspaceModel::isLatest(int load) const { return load == m_load; }

void WorkspaceModel::load() {}
