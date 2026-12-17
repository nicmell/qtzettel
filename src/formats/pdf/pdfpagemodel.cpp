#include "pdfpagemodel.h"

#include "pdfengine.h"

#include <algorithm>
#include <chrono>
#include <utility>

using namespace std::chrono_literals;

namespace {

QList<QSizeF> sizesOf(const PdfEngine::Document *document, int first,
                      int last) {
  QList<QSizeF> sizes;
  if (document == nullptr) {
    return sizes;
  }
  sizes.reserve(last - first + 1);
  for (int page = first; page <= last; ++page) {
    sizes.append(document->pdf.pagePointSize(page));
  }
  return sizes;
}

} // namespace

PdfPageModel::PdfPageModel(int file, QObject *parent)
    : QAbstractListModel(parent), m_file(file) {
  m_ask.setSingleShot(true);
  m_ask.setInterval(0ms);
  connect(&m_ask, &QTimer::timeout, this, &PdfPageModel::askBlocks);
}

int PdfPageModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : m_pageCount;
}

QVariant PdfPageModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid) ||
      role != PointSizeRole) {
    return {};
  }
  const int block = index.row() / blockSize;
  const auto found = m_blocks.constFind(block);
  if (found != m_blocks.cend()) {
    return found->value(index.row() % blockSize, m_firstPage);
  }
  if (!m_asked.contains(block)) {
    m_asked.insert(block);
    m_wanted.append(block);
    m_ask.start();
  }
  return m_firstPage;
}

QHash<int, QByteArray> PdfPageModel::roleNames() const {
  return {{PointSizeRole, "pointSize"}};
}

QSizeF PdfPageModel::largestPage() const { return m_largestPage; }

void PdfPageModel::show(int pageCount, QSizeF firstPage, bool keepsRows) {
  ++m_load;
  m_blocks.clear();
  m_asked.clear();
  m_wanted.clear();
  m_firstPage = firstPage.expandedTo(QSizeF(0, 0));
  const int kept = keepsRows ? std::min(m_pageCount, pageCount) : 0;
  if (!keepsRows) {
    beginResetModel();
    m_pageCount = pageCount;
    endResetModel();
  } else if (pageCount < m_pageCount) {
    beginRemoveRows({}, pageCount, m_pageCount - 1);
    m_pageCount = pageCount;
    endRemoveRows();
  } else if (pageCount > m_pageCount) {
    beginInsertRows({}, m_pageCount, pageCount - 1);
    m_pageCount = pageCount;
    endInsertRows();
  }
  if (kept > 0) {
    Q_EMIT dataChanged(index(0), index(kept - 1), {PointSizeRole});
  }
  setLargestPage(m_firstPage);
}

void PdfPageModel::askBlocks() {
  PdfEngine *engine = PdfEngine::instance();
  const QList<int> wanted = std::exchange(m_wanted, {});
  if (engine == nullptr) {
    return;
  }
  for (const int block : wanted) {
    const int first = block * blockSize;
    const int last = std::min(first + blockSize, m_pageCount) - 1;
    engine
        ->run<QList<QSizeF>>(m_file, PdfEngine::Lane::Visible,
                             [first, last](PdfEngine::Document *document) {
                               return sizesOf(document, first, last);
                             })
        .then(this, [this, block, load = m_load](const QList<QSizeF> &sizes) {
          if (load == m_load) {
            took(block, sizes);
          }
        });
  }
}

void PdfPageModel::took(int block, const QList<QSizeF> &sizes) {
  if (sizes.isEmpty()) {
    return;
  }
  m_blocks.insert(block, sizes);
  QSizeF largest = m_largestPage;
  for (const QSizeF &size : sizes) {
    largest = largest.expandedTo(size);
  }
  const int first = block * blockSize;
  Q_EMIT dataChanged(index(first),
                     index(first + static_cast<int>(sizes.size()) - 1),
                     {PointSizeRole});
  setLargestPage(largest);
}

void PdfPageModel::setLargestPage(QSizeF size) {
  if (size == m_largestPage) {
    return;
  }
  m_largestPage = size;
  Q_EMIT largestPageChanged();
}
