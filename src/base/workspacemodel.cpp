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
    connectWorkspace();
  }
  Q_EMIT workspaceChanged();
  load();
}

void WorkspaceModel::connectWorkspace() {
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
            &WorkspaceModel::documentsChanged);
  } else if (m_reloads.testFlag(Reload::Folders)) {
    connect(m_workspace, &Workspace::documentsChanged, this,
            [this](const QStringList &paths) {
              if (paths.isEmpty()) {
                load();
              }
            });
  }
  if (m_reloads.testFlag(Reload::Note)) {
    m_document = m_workspace->documentPath();
    connect(m_workspace, &Workspace::documentChanged, this,
            &WorkspaceModel::documentChanged);
  }
  if (m_reloads.testFlag(Reload::Bin)) {
    connect(m_workspace, &Workspace::binChanged, this, &WorkspaceModel::load);
  }
}

int WorkspaceModel::startLoad() {
  ++m_load;
  // A load that replaces a reset before its answer resets too.
  if (m_keepingRows && m_resetLoad <= m_answeredLoad) {
    m_keptLoad = m_load;
  } else {
    m_resetLoad = m_load;
  }
  return m_load;
}

bool WorkspaceModel::isLatest(int load) const {
  if (load != m_load) {
    return false;
  }
  m_answeredLoad = load;
  return true;
}

bool WorkspaceModel::keepsRows(int load) const { return load == m_keptLoad; }

void WorkspaceModel::documentsChanged(const QStringList &paths) {
  m_keepingRows = !paths.isEmpty();
  load();
  m_keepingRows = false;
}

void WorkspaceModel::documentChanged() {
  const QString document = m_workspace->documentPath();
  m_keepingRows = document == m_document;
  m_document = document;
  load();
  m_keepingRows = false;
}

void WorkspaceModel::load() {}
