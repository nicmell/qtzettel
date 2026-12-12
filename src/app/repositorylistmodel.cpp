#include "repositorylistmodel.h"

#include <QDesktopServices>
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
    connect(m_workspace, &Workspace::repositoryChanged, this,
            &RepositoryListModel::load);
  }
  Q_EMIT workspaceChanged();
  load();
}

bool RepositoryListModel::includesHidden() const { return m_includesHidden; }

void RepositoryListModel::setIncludesHidden(bool included) {
  if (included == m_includesHidden) {
    return;
  }
  m_includesHidden = included;
  Q_EMIT includesHiddenChanged();
  load();
}

void RepositoryListModel::open(int row) {
  if (isRow(row)) {
    m_workspace->setRepositoryId(
        m_repositories.at(row).id.toString(QUuid::WithoutBraces));
  }
}

void RepositoryListModel::setHidden(int row, bool hidden) {
  if (isRow(row)) {
    m_workspace->setRepositoryHidden(m_repositories.at(row).id, hidden);
  }
}

void RepositoryListModel::moveUp(int row) {
  if (isRow(row)) {
    m_workspace->moveRepository(m_repositories.at(row).id, -1);
  }
}

void RepositoryListModel::moveDown(int row) {
  if (isRow(row)) {
    m_workspace->moveRepository(m_repositories.at(row).id, 1);
  }
}

void RepositoryListModel::createAtOnce() {
  if (m_workspace) {
    m_workspace->createRepositoryAtOnce();
  }
}

void RepositoryListModel::showFolder(int row) {
  if (isRow(row) && !QDesktopServices::openUrl(m_workspace->repositoryUrl(
                        m_repositories.at(row).id))) {
    Q_EMIT failed(
        tr("No app shows the folder of %1").arg(m_repositories.at(row).title));
  }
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
  case CurrentRole:
    return m_workspace && repository.id.toString(QUuid::WithoutBraces) ==
                              m_workspace->repositoryId();
  default:
    return {};
  }
}

QHash<int, QByteArray> RepositoryListModel::roleNames() const {
  return {{IdRole, "repositoryId"},
          {TitleRole, "title"},
          {HiddenRole, "hidden"},
          {CurrentRole, "current"}};
}

void RepositoryListModel::load() {
  beginResetModel();
  m_repositories =
      m_workspace ? m_workspace->repositories() : QList<Repository>();
  if (!m_includesHidden) {
    m_repositories.removeIf(
        [](const Repository &repository) { return repository.hidden; });
  }
  endResetModel();
}

bool RepositoryListModel::isRow(int row) const {
  return m_workspace && row >= 0 && row < m_repositories.size();
}
