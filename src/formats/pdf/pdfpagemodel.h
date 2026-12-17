#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QFuture>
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

// A match of a find in the text of a page: the index of its first character
// in the text of the page, and its length.
struct PdfTextRun {
  int index = 0;
  int length = 0;
};

Q_DECLARE_TYPEINFO(PdfTextRun, Q_PRIMITIVE_TYPE);

// A match of a find: its page, from 0, and its place among the matches of the
// page. -1 for none.
struct PdfMatch {
  int page = -1;
  int ordinal = -1;

  friend bool operator==(const PdfMatch &, const PdfMatch &) = default;
};

// One rectangle of a match of a find on a page.
struct PdfMark {
  Q_GADGET
  QML_VALUE_TYPE(pdfMark)
  Q_PROPERTY(QRectF rect MEMBER rect FINAL)
  Q_PROPERTY(bool current MEMBER current FINAL)

public:
  // Q_GADGET declares member functions, so the check takes it for a class.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // In points of the page.
  QRectF rect;
  // A rectangle of the current match.
  bool current = false;
  // NOLINTEND(misc-non-private-member-variables-in-classes)
};

// The pages of a PdfFile, one row for each page. The sizes of the pages come
// from the engine in blocks, at the first read of a row of the block.
class PdfPageModel final : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("PdfFile makes its pages")
  // PDF-04: the role thumbnail gives images with inverted colors.
  Q_PROPERTY(bool darkThumbnails READ darkThumbnails WRITE setDarkThumbnails
                 NOTIFY darkThumbnailsChanged FINAL)

public:
  enum Role {
    // QSizeF, in points. The size of the first page until the block of the
    // row comes.
    PointSizeRole = Qt::UserRole + 1,
    // QList<PdfLinkArea>. Empty until the links of the page come: PDF-06.
    LinksRole,
    // QList<PdfMark>: PDF-07. The rectangles come for the pages that a view
    // reads.
    MarksRole,
    // QUrl: PDF-08, a small image of the page in the lane Thumbnail.
    ThumbnailRole,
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
  [[nodiscard]] bool darkThumbnails() const;
  void setDarkThumbnails(bool dark);
  // The matches of a find on `page`.
  void showMatches(int page, const QList<PdfTextRun> &runs);
  void clearMatches();
  void setCurrentMatch(PdfMatch match);
  // The links and the marks of `page` that did not come are not wanted. The
  // next read asks again.
  void dropPage(int page);

Q_SIGNALS:
  void largestPageChanged();
  void darkThumbnailsChanged();

private:
  void askBlocks();
  void askLinks();
  void askMarks();
  // The marks of `page`, which this call asks for when they did not come.
  [[nodiscard]] QList<PdfMark> marksAt(int page) const;
  // Forgets the matches, and the answers of the engine for them.
  void dropMatches();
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
  // The asks of links and of marks that did not come, by page.
  QHash<int, QFuture<QList<PdfLinkArea>>> m_linkTasks;
  QHash<int, QFuture<QList<QList<QRectF>>>> m_markTasks;
  bool m_darkThumbnails = false;
  // The number of the matches, for the answers of the engine.
  int m_find = 0;
  QHash<int, QList<PdfTextRun>> m_matches;
  // The rectangles of each match of a page, in the order of its runs.
  QHash<int, QList<QList<QRectF>>> m_marks;
  mutable QSet<int> m_marksAsked;
  mutable QList<int> m_marksWanted;
  PdfMatch m_currentMatch;
};
