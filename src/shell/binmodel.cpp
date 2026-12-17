#include "binmodel.h"

#include "fileoperations.h"

#include <QLocale>
#include <QUuid>

#include <algorithm>

using namespace Qt::StringLiterals;

BinModel::BinModel(QObject *parent)
    : WorkspaceModel(parent, Reload::Repository | Reload::Bin) {}

void BinModel::restore(const QString &id) {
  if (workspace() != nullptr) {
    workspace()->restore(QUuid::fromString(id));
  }
}

void BinModel::deleteForever(const QString &id) {
  if (workspace() != nullptr) {
    workspace()->deleteForever(QUuid::fromString(id));
  }
}

int BinModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant BinModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const BinItem &item = m_items.at(index.row());
  switch (role) {
  case IdRole:
    return item.id.toString(QUuid::WithoutBraces);
  case PathRole:
    return item.path;
  case Qt::DisplayRole:
  case NameRole:
    return nameOf(item.path);
  case DetailRole: {
    const QString date =
        QLocale().toString(item.deleted.toLocalTime(), u"d MMM yyyy");
    const QString folder = parentOf(item.path);
    return folder.isEmpty() ? tr("Deleted on %1").arg(date)
                            : tr("In %1, deleted on %2").arg(folder, date);
  }
  default:
    return {};
  }
}

QHash<int, QByteArray> BinModel::roleNames() const {
  return {{IdRole, "itemId"},
          {PathRole, "path"},
          {NameRole, "name"},
          {DetailRole, "detail"}};
}

void BinModel::load() {
  const int load = startLoad();
  if (workspace() == nullptr || workspace()->repositoryId().isEmpty()) {
    beginResetModel();
    m_items.clear();
    endResetModel();
    return;
  }
  workspace()->binItems().then(
      this, [this, load](const std::expected<QList<BinItem>, QString> &items) {
        if (!isLatest(load)) {
          return;
        }
        beginResetModel();
        m_items = items.value_or(QList<BinItem>());
        std::ranges::stable_sort(m_items, std::ranges::greater(),
                                 &BinItem::deleted);
        endResetModel();
        if (!items) {
          Q_EMIT failed(items.error());
        }
      });
}
