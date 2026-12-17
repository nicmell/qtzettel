#include "attributemodel.h"

using namespace Qt::StringLiterals;

AttributeModel::AttributeModel(QObject *parent)
    : WorkspaceModel(parent, Reload::Repository | Reload::Notes) {}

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
  if (workspace() != nullptr && row >= 0 && row < m_rows.size()) {
    workspace()->requestSearch(m_rows.at(row).value);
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
  const int load = startLoad();
  if (workspace() == nullptr || !m_configuration ||
      workspace()->repositoryId().isEmpty()) {
    show({}, false);
    return;
  }
  workspace()
      ->attributes(m_configuration->attributeKeys())
      .then(this, [this, load](
                      const std::expected<AttributeContent, QString> &content) {
        if (!isLatest(load)) {
          return;
        }
        if (!content) {
          show({}, false);
          Q_EMIT failed(content.error());
          return;
        }
        show(*content, keepsRows(load));
      });
}

void AttributeModel::show(const AttributeContent &content, bool keepsRows) {
  QList<Row> rows;
  qsizetype size = content.tags.size() + content.authors.size();
  for (const NoteAttribute &attribute : content.properties) {
    size += attribute.values.size();
  }
  rows.reserve(size);
  for (const TagCount &tag : content.tags) {
    rows.append({.group = tr("Tags"),
                 .value = {.attribute = u"tags"_s, .value = tag.display},
                 .count = tag.notes});
  }
  for (const NoteName &author : content.authors) {
    rows.append({.group = tr("Authors"),
                 .value = {.attribute = u"authors"_s, .value = author.display},
                 .count = -1});
  }
  for (const NoteAttribute &attribute : content.properties) {
    for (const QString &value : attribute.values) {
      rows.append({.group = attribute.key,
                   .value = {.attribute = attribute.key, .value = value},
                   .count = -1});
    }
  }
  if (!keepsRows) {
    beginResetModel();
    m_rows = std::move(rows);
    endResetModel();
    return;
  }
  const bool moved = updateRows(m_rows, rows, [](const Row &row) {
    return row.value.attribute + u'\n' + row.value.value;
  });
  // The first row of a group can change without a change of its own.
  if (moved && !m_rows.isEmpty()) {
    Q_EMIT dataChanged(index(0), index(rowCount() - 1), {FirstInGroupRole});
  }
}
