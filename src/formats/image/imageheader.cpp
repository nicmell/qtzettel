#include "imageheader.h"

#include "filenames.h"

#include <QImage>
#include <QImageIOHandler>
#include <QImageReader>

ImageHeader readImageHeader(QIODevice *device, const QString &fileName) {
  const QImageReader reader(device);
  ImageHeader header;
  const QByteArray format = reader.format();
  header.kindName = format.isEmpty()
                        ? FileNames::extensionOf(fileName).toString().toUpper()
                        : QString::fromLatin1(format).toUpper();
  QSize size = reader.size();
  if (!size.isValid()) {
    return header;
  }
  if (reader.transformation().testFlag(
          QImageIOHandler::TransformationRotate90)) {
    size.transpose();
  }
  header.readable = true;
  header.size = size;
  header.vector = format == "svg" || format == "svgz";
  header.animated = reader.supportsAnimation() && reader.imageCount() > 1;
  if (const QImage::Format decoded = reader.imageFormat();
      decoded != QImage::Format_Invalid) {
    constexpr int bitsPerByte = 8;
    header.bytesPerPixel =
        (QImage::toPixelFormat(decoded).bitsPerPixel() + bitsPerByte - 1) /
        bitsPerByte;
  }
  return header;
}
