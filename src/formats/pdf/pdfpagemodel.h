#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// One rectangle of a link of a page.
struct PdfLinkArea {
  Q_GADGET
  QML_VALUE_TYPE(pdfLinkArea)
  Q_PROPERTY(QRectF rect MEMBER rect FINAL)
  Q_PROPERTY(int page MEMBER page FINAL)
  Q_PROPERTY(qreal top MEMBER top FINAL)
  Q_PROPERTY(QUrl url MEMBER url FINAL)

public:
  // Q_GADGET declares member functions, so the check takes it for a class.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // In points of the page.
  QRectF rect;
  // The page that the link goes to, from 0, or -1 for a link to `url`.
  int page = -1;
  // The place on that page, in points from its top, or -1 for its top.
  qreal top = -1;
  QUrl url;
  // NOLINTEND(misc-non-private-member-variables-in-classes)
};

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
    // QList<PdfLinkArea>. Empty until the links of the page come: PDF-06.
    LinksRole,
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
  void askLinks();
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
  QHash<int, QList<PdfLinkArea>> m_links;
  // The pages whose links data() asked for, and the ones that askLinks() did
  // not send yet.
  mutable QSet<int> m_linksAsked;
  mutable QList<int> m_linksWanted;
};
