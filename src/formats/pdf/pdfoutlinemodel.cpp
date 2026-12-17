#include "pdfoutlinemodel.h"

int PdfOutlineModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_entries.size());
}

QVariant PdfOutlineModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const PdfOutlineEntry &entry = m_entries.at(index.row());
  switch (role) {
  case TitleRole:
    return entry.title;
  case LevelRole:
    return entry.level;
  case PageRole:
    return entry.page;
  case TopRole:
    return entry.top;
  default:
    return {};
  }
}

QHash<int, QByteArray> PdfOutlineModel::roleNames() const {
  return {{TitleRole, "title"},
          {LevelRole, "level"},
          {PageRole, "page"},
          {TopRole, "placeTop"}};
}

void PdfOutlineModel::show(const QList<PdfOutlineEntry> &entries) {
  beginResetModel();
  m_entries = entries;
  endResetModel();
}
