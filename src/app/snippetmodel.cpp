#include "snippetmodel.h"

SnippetModel::SnippetModel(QObject *parent) : QAbstractListModel(parent) {}

Workspace *SnippetModel::workspace() const { return m_workspace; }

void SnippetModel::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  m_workspace = workspace;
  load();
  Q_EMIT workspaceChanged();
}

void SnippetModel::add(const QString &name, const QString &expansion) {
  if (refusesChanges()) {
    return;
  }
  const auto row = static_cast<int>(m_snippets.size());
  beginInsertRows({}, row, row);
  m_snippets.append({.name = name.trimmed(), .expansion = expansion});
  endInsertRows();
  save();
}

void SnippetModel::change(int row, const QString &name,
                          const QString &expansion) {
  if (refusesChanges() || row < 0 || row >= m_snippets.size()) {
    return;
  }
  m_snippets[row] = {.name = name.trimmed(), .expansion = expansion};
  Q_EMIT dataChanged(index(row), index(row));
  save();
}

void SnippetModel::remove(int row) {
  if (refusesChanges() || row < 0 || row >= m_snippets.size()) {
    return;
  }
  beginRemoveRows({}, row, row);
  m_snippets.removeAt(row);
  endRemoveRows();
  save();
}

int SnippetModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_snippets.size());
}

QVariant SnippetModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const Snippet &snippet = m_snippets.at(index.row());
  switch (role) {
  case NameRole:
    return snippet.name;
  case ExpansionRole:
    return snippet.expansion;
  default:
    return {};
  }
}

QHash<int, QByteArray> SnippetModel::roleNames() const {
  return {{NameRole, "name"}, {ExpansionRole, "expansion"}};
}

void SnippetModel::load() {
  if (!m_workspace) {
    return;
  }
  m_workspace->snippets().then(
      this, [this](const std::expected<QList<Snippet>, QString> &snippets) {
        if (!snippets) {
          Q_EMIT failed(snippets.error());
          return;
        }
        beginResetModel();
        m_snippets = *snippets;
        m_loaded = true;
        endResetModel();
      });
}

bool SnippetModel::refusesChanges() {
  if (!m_loaded) {
    Q_EMIT failed(tr("The snippets did not load, so they cannot change"));
  }
  return !m_loaded;
}

void SnippetModel::save() {
  if (m_workspace) {
    m_workspace->saveSnippets(m_snippets);
  }
}
