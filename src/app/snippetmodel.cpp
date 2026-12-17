#include "snippetmodel.h"

SnippetModel::SnippetModel(QObject *parent)
    : WorkspaceModel(parent, Reloads()) {}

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
  if (workspace() == nullptr) {
    return;
  }
  workspace()
      ->appWork<QList<Snippet>>(
          [](const AppPaths &paths) { return SnippetStore::load(paths); })
      .then(this,
            [this](const std::expected<QList<Snippet>, QString> &snippets) {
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
  Workspace *const target = workspace();
  if (target == nullptr) {
    return;
  }
  // The page can close before the save ends.
  target
      ->appWork<void>([snippets = m_snippets](const AppPaths &paths) {
        return SnippetStore::save(paths, snippets);
      })
      .then(target, [target](const std::expected<void, QString> &saved) {
        if (!saved) {
          Q_EMIT target->failed(saved.error());
        }
      });
}
