#include "pdfimageprovider.h"

#include "pageimagerequest.h"
#include "pdfengine.h"

#include <QColor>
#include <QImage>
#include <QMetaObject>
#include <QPdfDocumentRenderOptions>
#include <QQuickTextureFactory>
#include <QRect>
#include <QRectF>
#include <QSizeF>

#include <atomic>
#include <memory>
#include <mutex>
#include <utility>

// The answer of the engine to one response.
struct PdfRenderJob {
  std::mutex mutex;
  // mutex guards response, image and error. The response is null once it is
  // gone.
  QQuickImageResponse *response = nullptr;
  QImage image;
  QString error;
  std::atomic_bool cancelled = false;
};

PdfImageResponse::PdfImageResponse(std::shared_ptr<PdfRenderJob> job)
    : m_job(std::move(job)) {
  const std::scoped_lock lock(m_job->mutex);
  m_job->response = this;
}

PdfImageResponse::~PdfImageResponse() {
  const std::scoped_lock lock(m_job->mutex);
  m_job->response = nullptr;
}

QQuickTextureFactory *PdfImageResponse::textureFactory() const {
  const std::scoped_lock lock(m_job->mutex);
  return m_job->image.isNull()
             ? nullptr
             : QQuickTextureFactory::textureFactoryForImage(m_job->image);
}

QString PdfImageResponse::errorString() const {
  const std::scoped_lock lock(m_job->mutex);
  return m_job->error;
}

void PdfImageResponse::cancel() { m_job->cancelled = true; }

namespace {

void finish(PdfRenderJob &job, QImage image, QString error) {
  const std::scoped_lock lock(job.mutex);
  job.image = std::move(image);
  job.error = std::move(error);
  // Qt Quick connects to finished() after requestImageResponse() returns.
  if (job.response != nullptr) {
    QMetaObject::invokeMethod(job.response, &QQuickImageResponse::finished,
                              Qt::QueuedConnection);
  }
}

QImage renderOf(QPdfDocument &pdf, const PageImageRequest &request,
                QSize requested) {
  const QSizeF points = pdf.pagePointSize(request.page);
  if (points.isEmpty()) {
    return {};
  }
  const QRectF part =
      request.part.isEmpty() ? QRectF(0, 0, 1, 1) : request.part;
  const QSizeF partPoints(part.width() * points.width(),
                          part.height() * points.height());
  const QSize size = PageImageRequest::limited(
      requested.isEmpty() ? partPoints.toSize() : requested);
  if (size.isEmpty()) {
    return {};
  }
  QPdfDocumentRenderOptions options;
  options.setRenderFlags(QPdfDocumentRenderOptions::RenderFlag::Annotations);
  if (!request.part.isEmpty()) {
    const qreal xScale = size.width() / partPoints.width();
    const qreal yScale = size.height() / partPoints.height();
    options.setScaledSize(
        QSizeF(points.width() * xScale, points.height() * yScale).toSize());
    // Qt PDF scales the part by (width - 1) / width of the clip.
    options.setScaledClipRect(QRect(qRound(part.x() * points.width() * xScale),
                                    qRound(part.y() * points.height() * yScale),
                                    size.width() + 1, size.height() + 1));
  }
  QImage image = pdf.render(request.page, size, options,
                            QImage::Format_ARGB32_Premultiplied, Qt::white);
  if (request.dark) {
    image.invertPixels();
  }
  return image;
}

} // namespace

QQuickImageResponse *
PdfImageProvider::requestImageResponse(const QString &id,
                                       const QSize &requestedSize) {
  auto job = std::make_shared<PdfRenderJob>();
  auto *response = new PdfImageResponse(job);
  const std::optional<PageImageRequest> request = PageImageRequest::parse(id);
  PdfEngine *engine = PdfEngine::instance();
  if (!request || engine == nullptr) {
    finish(*job, {}, tr("No page image at %1").arg(id));
    return response;
  }
  const QString gone = tr("The file of %1 is closed").arg(id);
  engine->post({.file = request->file,
                .lane = request->thumbnail ? PdfEngine::Lane::Thumbnail
                                           : PdfEngine::Lane::Visible,
                .page = request->thumbnail ? -1 : request->page,
                .run =
                    [job, image = *request, requestedSize,
                     gone](PdfEngine::Document *document) {
                      if (document == nullptr) {
                        finish(*job, {}, gone);
                        return;
                      }
                      finish(*job,
                             renderOf(document->pdf, image, requestedSize), {});
                    },
                .drop = [job] { finish(*job, {}, {}); },
                .cancelled = [job] { return job->cancelled.load(); }});
  return response;
}
