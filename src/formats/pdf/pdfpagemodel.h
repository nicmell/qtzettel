#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QSet>
#include <QSizeF>
#include <QTimer>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// The pages of a PdfFile, one row for each page. The sizes of the pages come
// from the engine in blocks, at the first read of a row of the block.
class PdfPageModel final : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("PdfFile makes its pages")

public:
  enum Role {
    // QSizeF, in points. The size of the first page until the block of the
    // row comes.
    PointSizeRole = Qt::UserRole + 1,
  };

  // The number of pages in a block of sizes.
  static constexpr int blockSize = 100;

  // The pages of the PdfFile with the number `file`.
  explicit PdfPageModel(int file, QObject *parent = nullptr);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

  // The widest width and the tallest height of the sizes that came, in
  // points.
  [[nodiscard]] QSizeF largestPage() const;
  // The pages of a new load. With `keepsRows`, the rows of the pages that the
  // load keeps stay, and the others come or go at the end. Without it, the
  // model resets.
  void show(int pageCount, QSizeF firstPage, bool keepsRows);

Q_SIGNALS:
  void largestPageChanged();

private:
  void askBlocks();
  void took(int block, const QList<QSizeF> &sizes);
  void setLargestPage(QSizeF size);

  int m_file;
  int m_pageCount = 0;
  QSizeF m_firstPage;
  QSizeF m_largestPage;
  // The number of the last show(), for the answers of the engine.
  int m_load = 0;
  QHash<int, QList<QSizeF>> m_blocks;
  // The blocks that data() asked for, and the ones that askBlocks() did not
  // send yet.
  mutable QSet<int> m_asked;
  mutable QList<int> m_wanted;
  mutable QTimer m_ask;
};
