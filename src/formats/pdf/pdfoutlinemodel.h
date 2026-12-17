#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// An entry of the outline of a PDF file.
struct PdfOutlineEntry {
  QString title;
  // 0 for an entry at the top.
  int level = 0;
  // From 0, or -1 for an entry with no place.
  int page = -1;
  // In points from the top of the page.
  qreal top = 0;
};

// PDF-08: the outline of a PdfFile, one row for each entry, in the order of
// the tree.
class PdfOutlineModel final : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("PdfFile makes its outline")

public:
  enum Role {
    TitleRole = Qt::UserRole + 1,
    LevelRole,
    PageRole,
    TopRole,
  };

  using QAbstractListModel::QAbstractListModel;

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

  void show(const QList<PdfOutlineEntry> &entries);

private:
  QList<PdfOutlineEntry> m_entries;
};
