#pragma once

#include <QQuickAsyncImageProvider>
#include <QQuickImageResponse>
#include <QQuickTextureFactory>
#include <QSize>
#include <QString>
#include <QtClassHelperMacros>

#include <memory>

struct PdfRenderJob;

// The page images of the PdfFiles of a QML engine, as
// image://pdf/<PageImageRequest::id()>. The engine renders each one at the
// requested size, within the limits of PageImageRequest, or at one pixel for
// each point when the request has no size.
class PdfImageProvider final : public QQuickAsyncImageProvider {
  Q_OBJECT

public:
  // An image of a PdfFile that is gone gives an error.
  QQuickImageResponse *
  requestImageResponse(const QString &id, const QSize &requestedSize) override;
};

// The answer of PdfImageProvider to one request. It emits finished() also
// after a cancel.
class PdfImageResponse final : public QQuickImageResponse {
  Q_OBJECT

public:
  explicit PdfImageResponse(std::shared_ptr<PdfRenderJob> job);
  ~PdfImageResponse() override;
  Q_DISABLE_COPY_MOVE(PdfImageResponse)

  // Null for no image.
  [[nodiscard]] QQuickTextureFactory *textureFactory() const override;
  [[nodiscard]] QString errorString() const override;
  // The engine drops the render if it did not start.
  void cancel() override;

private:
  std::shared_ptr<PdfRenderJob> m_job;
};
