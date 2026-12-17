#pragma once

#include <QIODevice>
#include <QSize>
#include <QString>

// What the header of an image file says, with no decode of its pixels.
struct ImageHeader {
  // False when no reader of the device knows the content.
  bool readable = false;
  // The size as the image shows, after its EXIF orientation.
  QSize size;
  // The name of the kind for the user, such as "JPEG".
  QString kindName;
  bool vector = false;
  bool animated = false;
  // Of the format that the reader decodes to, such as 8 for a PNG of 16 bits
  // a channel. The memory limit of the readers counts them.
  int bytesPerPixel = 4;
};

// Reads the header of the image in `device`. `fileName` names the kind when the
// reader gives no name, as for HEIC.
ImageHeader readImageHeader(QIODevice *device, const QString &fileName);
