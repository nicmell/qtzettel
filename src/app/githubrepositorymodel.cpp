#include "githubrepositorymodel.h"

#include "textkey.h"

using namespace Qt::StringLiterals;

GitHubRepositoryModel::GitHubRepositoryModel(QObject *parent)
    : QAbstractListModel(parent) {}

QString GitHubRepositoryModel::filter() const { return m_filter; }

void GitHubRepositoryModel::setFilter(const QString &filter) {
  if (filter == m_filter) {
    return;
  }
  m_filter = filter;
  show();
  Q_EMIT filterChanged();
}

int GitHubRepositoryModel::count() const {
  return static_cast<int>(m_shown.size());
}

void GitHubRepositoryModel::setRepositories(
    const QList<GitHubRepository> &repositories) {
  m_repositories = repositories;
  show();
}

std::optional<GitHubRepository> GitHubRepositoryModel::at(int row) const {
  if (row < 0 || row >= m_shown.size()) {
    return std::nullopt;
  }
  return m_repositories.at(m_shown.at(row));
}

int GitHubRepositoryModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : count();
}

QVariant GitHubRepositoryModel::data(const QModelIndex &index, int role) const {
  const std::optional<GitHubRepository> repository = at(index.row());
  if (!index.isValid() || !repository) {
    return {};
  }
  switch (role) {
  case FullNameRole:
    return repository->fullName;
  case PrivateRole:
    return repository->isPrivate;
  default:
    return {};
  }
}

QHash<int, QByteArray> GitHubRepositoryModel::roleNames() const {
  return {{FullNameRole, "fullName"_ba}, {PrivateRole, "privateRepository"_ba}};
}

void GitHubRepositoryModel::show() {
  const QString key = comparisonKey(m_filter.trimmed());
  beginResetModel();
  m_shown.clear();
  for (qsizetype index = 0; index < m_repositories.size(); ++index) {
    if (comparisonKey(m_repositories.at(index).fullName).contains(key)) {
      m_shown.append(index);
    }
  }
  endResetModel();
  Q_EMIT countChanged();
}
