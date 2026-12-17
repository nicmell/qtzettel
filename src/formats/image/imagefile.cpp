#include "imagefile.h"

#include "fileoperations.h"
#include "imageformat.h"
#include "imageheader.h"

#include <QDesktopServices>
#include <QFile>
#include <QFuture>
#include <QImageReader>
#include <QThreadPool>
#include <QtConcurrentRun>

namespace {

constexpr qint64 mebibyte = qint64{1024} * 1024;
constexpr qint64 bytesPerPixel = 4;

ImageHeader headerOf(const QString &file) {
  QFile device(file);
  if (!device.open(QIODevice::ReadOnly)) {
    return {};
  }
  return readImageHeader(&device, file);
}

ImageFile::Kind kindOf(const ImageHeader &header) {
  if (!header.readable) {
    return ImageFile::Kind::Broken;
  }
  if (header.vector) {
    return ImageFile::Kind::Vector;
  }
  return header.animated ? ImageFile::Kind::Animated : ImageFile::Kind::Still;
}

} // namespace

ImageFile::ImageFile(QObject *parent) : QObject(parent) {}

Workspace *ImageFile::workspace() const { return m_workspace; }

void ImageFile::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this, &ImageFile::read);
  }
  Q_EMIT workspaceChanged();
  read();
}

QUrl ImageFile::url() const { return m_url; }

QSize ImageFile::size() const { return m_size; }

ImageFile::Kind ImageFile::kind() const { return m_kind; }

bool ImageFile::tooLarge() const { return m_tooLarge; }

QString ImageFile::problem() const {
  if (m_kind == Kind::None) {
    return {};
  }
  return m_tooLarge ? tr("This image is too large to show. Open it in another "
                         "app.")
                    : tr("This file is not an image that the app can show.");
}

void ImageFile::showInFolder() {
  if (!m_workspace || m_workspace->documentPath().isEmpty()) {
    return;
  }
  const QUrl folder =
      m_workspace->fileUrl(parentOf(m_workspace->documentPath()));
  if (!QDesktopServices::openUrl(folder)) {
    Q_EMIT failed(tr("No app opens %1").arg(folder.toLocalFile()));
  }
}

void ImageFile::read() {
  const int request = ++m_request;
  if (!m_workspace || m_workspace->documentFormat() != imageFormatId) {
    return;
  }
  const QUrl url = m_workspace->fileUrl(m_workspace->documentPath());
  QtConcurrent::run(QThreadPool::globalInstance(), headerOf, url.toLocalFile())
      .then(this, [this, request, url](const ImageHeader &header) {
        if (request != m_request) {
          return;
        }
        const qint64 limit = qint64{QImageReader::allocationLimit()} * mebibyte;
        m_url = url;
        m_size = header.size;
        m_kind = kindOf(header);
        m_tooLarge =
            header.readable && limit > 0 &&
            qint64{header.size.width()} * header.size.height() * bytesPerPixel >
                limit;
        Q_EMIT changed();
      });
}
