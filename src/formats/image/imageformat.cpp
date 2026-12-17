#include "imageformat.h"

#include "filenames.h"
#include "imageheader.h"

#include <QImageReader>

#include <limits>

using namespace Qt::StringLiterals;

namespace {

// A new version makes the next scan read every image again. It goes up when
// readFacts() gives other facts for the same file.
constexpr int factsVersionNumber = 1;

} // namespace

ImageFormat::ImageFormat() {
  const QList<QByteArray> supported = QImageReader::supportedImageFormats();
  for (const QString &extension :
       {u"png"_s, u"jpg"_s, u"jpeg"_s, u"gif"_s, u"svg"_s, u"bmp"_s, u"ico"_s,
        u"webp"_s, u"tif"_s, u"tiff"_s, u"heic"_s, u"heif"_s}) {
    if (supported.contains(extension.toLatin1())) {
      m_extensions.append(extension);
    }
  }
}

QString ImageFormat::id() const { return imageFormatId.toString(); }

QStringList ImageFormat::extensions() const { return m_extensions; }

qint64 ImageFormat::factsLimit() const {
  return std::numeric_limits<qint64>::max();
}

QByteArray ImageFormat::factsVersion(const FactsContext &) const {
  return QByteArray::number(factsVersionNumber);
}

DocumentFacts ImageFormat::readFacts(const FactsSource &source,
                                     const FactsContext &) const {
  DocumentFacts facts;
  facts.title = FileNames::stemOf(source.fileName).toString();
  const ImageHeader header = readImageHeader(source.file, source.fileName);
  facts.preview =
      header.readable
          ? tr("%1 × %2, %3")
                .arg(QString::number(header.size.width()),
                     QString::number(header.size.height()), header.kindName)
          : header.kindName;
  return facts;
}

std::optional<MergedFile>
ImageFormat::merged(const FileVersions &versions) const {
  return MergedFile{.bytes = versions.ours, .keepsTheirs = true};
}
