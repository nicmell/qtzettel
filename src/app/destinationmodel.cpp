#include "destinationmodel.h"

#include "fileoperations.h"
#include "repository.h"

#include <algorithm>

DestinationModel::DestinationModel(QObject *parent)
    : QAbstractListModel(parent) {}

Workspace *DestinationModel::workspace() const { return m_workspace; }

void DestinationModel::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::repositoryChanged, this,
            &DestinationModel::load);
    connect(m_workspace, &Workspace::notesChanged, this,
            &DestinationModel::load);
  }
  Q_EMIT workspaceChanged();
  load();
}

QString DestinationModel::repositoryId() const { return m_repositoryId; }

void DestinationModel::setRepositoryId(const QString &id) {
  if (id == m_repositoryId) {
    return;
  }
  m_repositoryId = id;
  Q_EMIT repositoryIdChanged();
  load();
}

QStringList DestinationModel::paths() const { return m_paths; }

void DestinationModel::setPaths(const QStringList &paths) {
  if (paths == m_paths) {
    return;
  }
  m_paths = paths;
  Q_EMIT pathsChanged();
  load();
}

void DestinationModel::copyTo(int row) { send(row, Transfer::Mode::Copy); }

void DestinationModel::moveTo(int row) { send(row, Transfer::Mode::Move); }

int DestinationModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_folders.size());
}

QVariant DestinationModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const QString &folder = m_folders.at(index.row());
  switch (role) {
  case PathRole:
    return folder;
  case Qt::DisplayRole:
  case NameRole: {
    if (!folder.isEmpty() || !m_workspace) {
      return nameOf(folder);
    }
    const QList<Repository> &repositories = m_workspace->repositories();
    const auto found =
        std::ranges::find(repositories, m_foldersRepository, &Repository::id);
    return found != repositories.cend() ? found->title : QString();
  }
  case DepthRole:
    return folder.isEmpty() ? 0 : static_cast<int>(folder.count(u'/')) + 1;
  default:
    return {};
  }
}

QHash<int, QByteArray> DestinationModel::roleNames() const {
  return {{PathRole, "path"}, {NameRole, "name"}, {DepthRole, "depth"}};
}

QUuid DestinationModel::target() const {
  if (!m_repositoryId.isEmpty() || !m_workspace) {
    return QUuid::fromString(m_repositoryId);
  }
  return QUuid::fromString(m_workspace->repositoryId());
}

void DestinationModel::load() {
  const QUuid repository = target();
  if (!m_workspace || repository.isNull()) {
    return;
  }
  const int load = ++m_load;
  const bool inside =
      repository == QUuid::fromString(m_workspace->repositoryId());
  m_workspace->foldersOf(repository)
      .then(this, [this, load, repository, inside, going = m_paths](
                      const std::expected<QStringList, QString> &found) {
        if (load != m_load) {
          return;
        }
        beginResetModel();
        m_foldersRepository = repository;
        m_folders = found.value_or(QStringList());
        if (inside) {
          m_folders.removeIf([&going](const QString &folder) {
            return std::ranges::any_of(going, [&folder](const QString &path) {
              return folder == path || folder.startsWith(path + u'/');
            });
          });
        }
        endResetModel();
        if (!found) {
          Q_EMIT failed(found.error());
        }
      });
}

void DestinationModel::send(int row, Transfer::Mode mode) {
  if (!m_workspace || row < 0 || row >= m_folders.size()) {
    return;
  }
  m_workspace->transfer({.paths = m_paths,
                         .repository = m_foldersRepository,
                         .folder = m_folders.at(row),
                         .mode = mode});
}
