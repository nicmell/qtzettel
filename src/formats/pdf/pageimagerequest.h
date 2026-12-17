#pragma once

#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringView>
#include <QUrl>
#include <QtTypes>

#include <optional>

// One page image: the part of an image://pdf URL after the host.
struct PageImageRequest {
  // A larger image renders at a lower resolution.
  static constexpr int maxSide = 4096;
  static constexpr qint64 maxPixels = qint64{8} * 1024 * 1024;
  // The name of the image provider of the images.
  static constexpr QStringView providerName = u"pdf";

  // The number of the PdfFile.
  int file = 0;
  int revision = 0;
  // From 0.
  int page = 0;
  bool dark = false;
  // The part of the page, in fractions of its size. Empty: the whole page.
  QRectF part;
  // A small image of the whole page, which waits for the other images.
  bool thumbnail = false;

  [[nodiscard]] static QString idOf(const PageImageRequest &request);
  // The URL of the image of `request`.
  [[nodiscard]] static QUrl sourceOf(const PageImageRequest &request);
  [[nodiscard]] static std::optional<PageImageRequest> parse(QStringView id);
  // `size` scaled down to the limits, with its aspect ratio.
  [[nodiscard]] static QSize limited(QSize size);
};
