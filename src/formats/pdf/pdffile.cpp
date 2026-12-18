#include "pdffile.h"

#include "pageimagerequest.h"
#include "pdfformat.h"
#include "pdfimageprovider.h"

#include <QModelIndex>
#include <QPdfBookmarkModel>
#include <QQmlEngine>
#include <QUuid>
#include <StorageKit/File.h>
#include <StorageKit/FileInfo.h>

#include <atomic>
#include <utility>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

// A larger file stays open at its URL: README.md, "PDF".
constexpr qint64 bytesInMemory = qint64{64} * 1024 * 1024;

int nextNumber() {
  static std::atomic_int last = 0;
  return ++last;
}

PdfFile::State stateOf(PdfOpened::Status status) {
  switch (status) {
  case PdfOpened::Status::Ready:
    return PdfFile::State::Ready;
  case PdfOpened::Status::NeedsPassword:
    return PdfFile::State::NeedsPassword;
  case PdfOpened::Status::Unsupported:
    return PdfFile::State::Unsupported;
  case PdfOpened::Status::Broken:
    break;
  }
  return PdfFile::State::Broken;
}

// The entries of the outline of `document`, in the order of the tree.
QList<PdfOutlineEntry> outlineOf(PdfEngine::Document *document) {
  QList<PdfOutlineEntry> entries;
  if (document == nullptr) {
    return entries;
  }
  QPdfBookmarkModel model;
  model.setDocument(&document->pdf);
  const auto roleOf = [](QPdfBookmarkModel::Role role) {
    return static_cast<int>(role);
  };
  // The entries left to visit, the next one last.
  std::vector<QModelIndex> left;
  left.reserve(static_cast<std::size_t>(model.rowCount()));
  for (int row = model.rowCount() - 1; row >= 0; --row) {
    left.push_back(model.index(row, 0));
  }
  while (!left.empty()) {
    const QModelIndex index = left.back();
    left.pop_back();
    entries.append(
        {.title = index.data(roleOf(QPdfBookmarkModel::Role::Title)).toString(),
         .level = index.data(roleOf(QPdfBookmarkModel::Role::Level)).toInt(),
         .page = index.data(roleOf(QPdfBookmarkModel::Role::Page)).toInt(),
         .top = index.data(roleOf(QPdfBookmarkModel::Role::Location))
                    .toPointF()
                    .y()});
    for (int row = model.rowCount(index) - 1; row >= 0; --row) {
      left.push_back(model.index(row, 0, index));
    }
  }
  return entries;
}

} // namespace

PdfFile::PdfFile(QObject *parent)
    : QObject(parent), m_number(nextNumber()),
      m_pages(new PdfPageModel(m_number, this)),
      m_outline(new PdfOutlineModel(this)) {
  connect(m_pages, &PdfPageModel::largestPageChanged, this,
          &PdfFile::largestPageChanged);
}

PdfFile::~PdfFile() {
  m_loading.cancel();
  if (PdfEngine *engine = PdfEngine::existing(); engine != nullptr) {
    engine->close(m_number);
  }
}

Workspace *PdfFile::workspace() const { return m_workspace; }

void PdfFile::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this, &PdfFile::read);
    connect(m_workspace, &Workspace::fragmentRequested, this,
            &PdfFile::requestFragment);
  }
  Q_EMIT workspaceChanged();
  read();
}

QUrl PdfFile::url() const { return m_url; }

PdfFile::State PdfFile::state() const { return m_state; }

bool PdfFile::passwordRejected() const { return m_passwordRejected; }

int PdfFile::pageCount() const { return m_pages->rowCount(); }

QSizeF PdfFile::largestPage() const { return m_pages->largestPage(); }

int PdfFile::revision() const { return m_revision; }

PdfPageModel *PdfFile::pages() const { return m_pages; }

PdfOutlineModel *PdfFile::outline() const { return m_outline; }

QUrl PdfFile::imageSource(int page, const QRectF &part, bool dark) const {
  const PageImageRequest request{.file = m_number,
                                 .revision = m_revision,
                                 .page = page,
                                 .dark = dark,
                                 .part = part,
                                 .thumbnail = false};
  return PageImageRequest::sourceOf(request);
}

void PdfFile::setShownPages(int first, int last) const {
  if (PdfEngine *engine = PdfEngine::instance(); engine != nullptr) {
    engine->setShownPages(m_number, {.first = first, .last = last});
  }
}

void PdfFile::dropPage(int page) { m_pages->dropPage(page); }

void PdfFile::unlock(const QString &password) {
  if (m_state != State::NeedsPassword) {
    return;
  }
  m_source.password = password;
  setState(State::NeedsPassword, false);
  load(false);
}

bool PdfFile::isOverLimit(QSizeF pixels) {
  const QSize size = pixels.toSize();
  return PageImageRequest::limited(size) != size;
}

int PdfFile::number() const { return m_number; }

void PdfFile::classBegin() {}

void PdfFile::componentComplete() {
  QQmlEngine *engine = qmlEngine(this);
  const QString name = PageImageRequest::providerName.toString();
  if (engine != nullptr && engine->imageProvider(name) == nullptr) {
    engine->addImageProvider(name, new PdfImageProvider);
  }
}

void PdfFile::read() {
  const int request = ++m_read;
  if (!m_workspace || m_workspace->documentFormat() != pdfFormatId) {
    return;
  }
  const QString path = m_workspace->documentPath();
  const QUrl url = m_workspace->fileUrl(path);
  const int documentLoad = m_workspace->documentLoad();
  m_workspace
      ->work<Read>(
          QUuid::fromString(m_workspace->repositoryId()),
          [path, url](DocumentWork &work) -> std::expected<Read, QString> {
            const StorageKit::FileInfo info = StorageKit::File(url).fileInfo();
            if (info.size() > bytesInMemory) {
              return Read{.stamp = {.size = info.size(),
                                    .modified = info.lastModified(),
                                    .hash = {}},
                          .bytes = {}};
            }
            auto content = work.files->read(path);
            if (!content) {
              return std::unexpected(content.error());
            }
            return Read{.stamp = content->stamp,
                        .bytes = std::move(content->bytes)};
          })
      .then(this, [this, request, documentLoad,
                   url](const std::expected<Read, QString> &read) {
        if (request == m_read) {
          took(documentLoad, url, read);
        }
      });
}

void PdfFile::requestFragment(const QString &fragment) {
  static constexpr QStringView pageKey = u"page=";
  static constexpr QStringView searchKey = u"search=";
  if (!m_workspace || m_workspace->documentFormat() != pdfFormatId) {
    return;
  }
  if (fragment.startsWith(pageKey)) {
    bool isNumber = false;
    const int page =
        QStringView(fragment).sliced(pageKey.size()).toInt(&isNumber);
    if (isNumber && page > 0) {
      Q_EMIT pageRequested(page - 1);
    }
  } else if (fragment.startsWith(searchKey) &&
             fragment.size() > searchKey.size()) {
    Q_EMIT findRequested(fragment.sliced(searchKey.size()));
  }
}

void PdfFile::took(int documentLoad, const QUrl &url,
                   const std::expected<Read, QString> &read) {
  const bool sameDocument = m_documentLoad == documentLoad;
  m_documentLoad = documentLoad;
  setUrl(url);
  if (!sameDocument) {
    m_source.password.clear();
    emptyPages();
    setState(State::Loading, false);
    if (m_workspace) {
      requestFragment(m_workspace->documentFragment());
    }
  }
  if (!read) {
    m_loading.cancel();
    ++m_load;
    m_stamp = {};
    emptyPages();
    if (PdfEngine *engine = PdfEngine::existing(); engine != nullptr) {
      engine->close(m_number);
    }
    setState(State::Broken, false);
    return;
  }
  if (sameDocument && read->stamp == m_stamp) {
    return;
  }
  m_stamp = read->stamp;
  const bool atItsUrl = read->stamp.size > bytesInMemory;
  m_source.bytes = atItsUrl ? QByteArray() : read->bytes;
  m_source.url = atItsUrl ? url : QUrl();
  load(sameDocument);
}

void PdfFile::emptyPages() {
  showPages(0, {}, false);
  ++m_revision;
  Q_EMIT revisionChanged();
}

void PdfFile::load(bool keepsRows) {
  PdfEngine *engine = PdfEngine::instance();
  if (engine == nullptr) {
    return;
  }
  m_loading.cancel();
  const int request = ++m_load;
  m_loading = engine->load(m_number, m_source);
  m_loading.then(this, [this, request, keepsRows](const PdfOpened &opened) {
    if (request == m_load) {
      show(opened, keepsRows);
    }
  });
}

void PdfFile::show(const PdfOpened &opened, bool keepsRows) {
  const bool ready = opened.status == PdfOpened::Status::Ready;
  showPages(ready ? opened.pageCount : 0, opened.firstPage, ready && keepsRows);
  ++m_revision;
  Q_EMIT revisionChanged();
  setState(stateOf(opened.status),
           opened.status == PdfOpened::Status::NeedsPassword &&
               !m_source.password.isEmpty());
  if (ready) {
    askOutline();
  } else {
    m_outline->show({});
  }
}

void PdfFile::askOutline() {
  PdfEngine *engine = PdfEngine::instance();
  if (engine == nullptr) {
    return;
  }
  engine
      ->run<QList<PdfOutlineEntry>>(m_number, PdfEngine::Lane::Near, outlineOf)
      .then(this,
            [this, request = m_load](const QList<PdfOutlineEntry> &entries) {
              if (request == m_load) {
                m_outline->show(entries);
              }
            });
}

void PdfFile::showPages(int pageCount, QSizeF firstPage, bool keepsRows) {
  if (!keepsRows) {
    m_outline->show({});
  }
  const int before = m_pages->rowCount();
  m_pages->show(pageCount, firstPage, keepsRows);
  if (m_pages->rowCount() != before) {
    Q_EMIT pageCountChanged();
  }
}

void PdfFile::setUrl(const QUrl &url) {
  if (url == m_url) {
    return;
  }
  m_url = url;
  Q_EMIT urlChanged();
}

void PdfFile::setState(State state, bool passwordRejected) {
  if (state == m_state && passwordRejected == m_passwordRejected) {
    return;
  }
  m_state = state;
  m_passwordRejected = passwordRejected;
  Q_EMIT stateChanged();
}
