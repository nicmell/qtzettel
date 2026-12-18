#include "imagefile.h"

#include "fileoperations.h"
#include "imageformat.h"
#include "imageheader.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QFuture>
#include <QImageReader>
#include <QThreadPool>
#include <QtConcurrentRun>

namespace {

constexpr qint64 mebibyte = qint64{1024} * 1024;

// The header of the image in `file`, and its stamp.
struct ImageRead {
  ImageHeader header;
  qint64 bytes = -1;
  QDateTime modified;
  QDateTime born;
};

ImageRead readOf(const QString &file) {
  const QFileInfo info(file);
  ImageRead read{.header = {},
                 .bytes = info.size(),
                 .modified = info.lastModified(),
                 .born = info.birthTime()};
  QFile device(file);
  if (device.open(QIODevice::ReadOnly)) {
    read.header = readImageHeader(&device, file);
  }
  return read;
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
  if (url != m_url && !m_url.isEmpty()) {
    m_url.clear();
    m_size = {};
    m_kind = Kind::None;
    m_tooLarge = false;
    m_stamp = {};
    Q_EMIT changed();
  }
  QtConcurrent::run(QThreadPool::globalInstance(), readOf, url.toLocalFile())
      .then(this, [this, request, url](const ImageRead &read) {
        const FileStamp stamp{
            .bytes = read.bytes, .modified = read.modified, .born = read.born};
        // A refresh reads the open document again also with no change: the
        // view keeps its zoom and its turn.
        if (request != m_request ||
            (url == m_url && stamp == m_stamp && m_kind != Kind::None)) {
          return;
        }
        const ImageHeader &header = read.header;
        m_stamp = stamp;
        const qint64 limit = qint64{QImageReader::allocationLimit()} * mebibyte;
        m_url = url;
        m_size = header.size;
        m_kind = kindOf(header);
        m_tooLarge = header.readable && limit > 0 &&
                     qint64{header.size.width()} * header.size.height() *
                             header.bytesPerPixel >
                         limit;
        Q_EMIT changed();
      });
}
