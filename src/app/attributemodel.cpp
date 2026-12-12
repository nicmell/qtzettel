#include "attributemodel.h"

using namespace Qt::StringLiterals;

AttributeModel::AttributeModel(QObject *parent) : QAbstractListModel(parent) {}

Workspace *AttributeModel::workspace() const { return m_workspace; }

void AttributeModel::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::repositoryChanged, this,
            &AttributeModel::load);
    connect(m_workspace, &Workspace::notesChanged, this, &AttributeModel::load);
  }
  Q_EMIT workspaceChanged();
  load();
}

AppConfiguration *AttributeModel::configuration() const {
  return m_configuration;
}

void AttributeModel::setConfiguration(AppConfiguration *configuration) {
  if (configuration == m_configuration) {
    return;
  }
  if (m_configuration) {
    disconnect(m_configuration, nullptr, this, nullptr);
  }
  m_configuration = configuration;
  if (m_configuration) {
    connect(m_configuration, &AppConfiguration::attributeKeysChanged, this,
            &AttributeModel::load);
  }
  Q_EMIT configurationChanged();
  load();
}

void AttributeModel::search(int row) {
  if (m_workspace && row >= 0 && row < m_rows.size()) {
    m_workspace->requestSearch(m_rows.at(row).value);
  }
}

int AttributeModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant AttributeModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const Row &row = m_rows.at(index.row());
  switch (role) {
  case GroupRole:
    return row.group;
  case Qt::DisplayRole:
  case NameRole:
    return row.value.value;
  case CountRole:
    return row.count;
  case FirstInGroupRole:
    return index.row() == 0 || m_rows.at(index.row() - 1).group != row.group;
  default:
    return {};
  }
}

QHash<int, QByteArray> AttributeModel::roleNames() const {
  return {{GroupRole, "group"},
          {NameRole, "name"},
          {CountRole, "count"},
          {FirstInGroupRole, "firstInGroup"}};
}

void AttributeModel::load() {
  const int load = ++m_load;
  if (!m_workspace || !m_configuration ||
      m_workspace->repositoryId().isEmpty()) {
    show({});
    return;
  }
  m_workspace->attributes(m_configuration->attributeKeys())
      .then(this, [this, load](
                      const std::expected<AttributeContent, QString> &content) {
        if (load != m_load) {
          return;
        }
        if (!content) {
          show({});
          Q_EMIT failed(content.error());
          return;
        }
        show(*content);
      });
}

void AttributeModel::show(const AttributeContent &content) {
  beginResetModel();
  m_rows.clear();
  for (const TagCount &tag : content.tags) {
    m_rows.append({.group = tr("Tags"),
                   .value = {.attribute = u"tags"_s, .value = tag.display},
                   .count = tag.notes});
  }
  for (const NoteName &author : content.authors) {
    m_rows.append(
        {.group = tr("Authors"),
         .value = {.attribute = u"authors"_s, .value = author.display},
         .count = -1});
  }
  for (const NoteAttribute &attribute : content.properties) {
    for (const QString &value : attribute.values) {
      m_rows.append({.group = attribute.key,
                     .value = {.attribute = attribute.key, .value = value},
                     .count = -1});
    }
  }
  endResetModel();
}
