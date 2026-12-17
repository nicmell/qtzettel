#pragma once

#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringView>
#include <QtTypes>

#include <optional>

// One page image: the part of an image://pdf URL after the host.
struct PageImageRequest {
  // A larger image renders at a lower resolution.
  static constexpr int maxSide = 4096;
  static constexpr qint64 maxPixels = qint64{8} * 1024 * 1024;

  // The number of the PdfFile.
  int file = 0;
  int revision = 0;
  // From 0.
  int page = 0;
  bool dark = false;
  // The part of the page, in fractions of its size. Empty: the whole page.
  QRectF part;

  [[nodiscard]] static QString idOf(const PageImageRequest &request);
  [[nodiscard]] static std::optional<PageImageRequest> parse(QStringView id);
  // `size` scaled down to the limits, with its aspect ratio.
  [[nodiscard]] static QSize limited(QSize size);
};
