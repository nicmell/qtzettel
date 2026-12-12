#include "repositorylistmodel.h"

#include <QUuid>

RepositoryListModel::RepositoryListModel(QObject *parent)
    : QAbstractListModel(parent) {}

Workspace *RepositoryListModel::workspace() const { return m_workspace; }

void RepositoryListModel::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::repositoriesChanged, this,
            &RepositoryListModel::load);
  }
  Q_EMIT workspaceChanged();
  load();
}

int RepositoryListModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_repositories.size());
}

QVariant RepositoryListModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const Repository &repository = m_repositories.at(index.row());
  switch (role) {
  case IdRole:
    return repository.id.toString(QUuid::WithoutBraces);
  case Qt::DisplayRole:
  case TitleRole:
    return repository.title;
  case HiddenRole:
    return repository.hidden;
  default:
    return {};
  }
}

QHash<int, QByteArray> RepositoryListModel::roleNames() const {
  return {{IdRole, "id"}, {TitleRole, "title"}, {HiddenRole, "hidden"}};
}

void RepositoryListModel::load() {
  beginResetModel();
  m_repositories =
      m_workspace ? m_workspace->repositories() : QList<Repository>();
  endResetModel();
}
