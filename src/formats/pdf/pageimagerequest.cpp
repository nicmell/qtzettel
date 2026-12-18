#include "pageimagerequest.h"

#include <QList>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

// The significant digits of a fraction of a part.
constexpr int fractionDigits = 8;
// The texts of an ID: file, revision, page and dark, then the part or the
// word of a thumbnail if any.
constexpr qsizetype wholePageTexts = 4;
constexpr qsizetype partTexts = 5;
constexpr qsizetype partNumbers = 4;
constexpr QStringView thumbnailText = u"thumbnail";

QString textOf(qreal fraction) {
  return QString::number(fraction, 'g', fractionDigits);
}

std::optional<QList<int>> integersOf(const QList<QStringView> &texts) {
  QList<int> numbers;
  numbers.reserve(texts.size());
  for (const QStringView text : texts) {
    bool ok = false;
    numbers.append(text.toInt(&ok));
    if (!ok) {
      return std::nullopt;
    }
  }
  return numbers;
}

std::optional<QRectF> partOf(QStringView text) {
  const QList<QStringView> texts = text.split(u',');
  if (texts.size() != partNumbers) {
    return std::nullopt;
  }
  QList<qreal> numbers;
  numbers.reserve(partNumbers);
  for (const QStringView number : texts) {
    bool ok = false;
    numbers.append(number.toDouble(&ok));
    if (!ok) {
      return std::nullopt;
    }
  }
  return QRectF(numbers.at(0), numbers.at(1), numbers.at(2), numbers.at(3));
}

} // namespace

QString PageImageRequest::idOf(const PageImageRequest &request) {
  QString id = u"%1/%2/%3/%4"_s.arg(request.file)
                   .arg(request.revision)
                   .arg(request.page)
                   .arg(request.dark ? 1 : 0);
  const QRectF &part = request.part;
  if (request.thumbnail) {
    id += u'/';
    id += thumbnailText;
  } else if (!part.isEmpty()) {
    id += u"/%1,%2,%3,%4"_s.arg(textOf(part.x()), textOf(part.y()),
                                textOf(part.width()), textOf(part.height()));
  }
  return id;
}

QUrl PageImageRequest::sourceOf(const PageImageRequest &request) {
  return QUrl(u"image://%1/%2"_s.arg(providerName, idOf(request)));
}

std::optional<PageImageRequest> PageImageRequest::parse(QStringView id) {
  const QList<QStringView> texts = id.split(u'/');
  if (texts.size() != wholePageTexts && texts.size() != partTexts) {
    return std::nullopt;
  }
  const auto numbers = integersOf(texts.first(wholePageTexts));
  if (!numbers || (numbers->at(3) != 0 && numbers->at(3) != 1)) {
    return std::nullopt;
  }
  PageImageRequest request{.file = numbers->at(0),
                           .revision = numbers->at(1),
                           .page = numbers->at(2),
                           .dark = numbers->at(3) == 1,
                           .part = {},
                           .thumbnail = false};
  if (texts.size() == partTexts && texts.at(wholePageTexts) == thumbnailText) {
    request.thumbnail = true;
  } else if (texts.size() == partTexts) {
    const auto part = partOf(texts.at(wholePageTexts));
    if (!part) {
      return std::nullopt;
    }
    request.part = *part;
  }
  return request;
}

QSize PageImageRequest::limited(QSize size) {
  if (size.isEmpty()) {
    return size;
  }
  qreal factor = std::min(
      1.0, maxSide / static_cast<qreal>(std::max(size.width(), size.height())));
  const qreal pixels =
      static_cast<qreal>(size.width()) * size.height() * factor * factor;
  if (pixels > static_cast<qreal>(maxPixels)) {
    factor *= std::sqrt(static_cast<qreal>(maxPixels) / pixels);
  }
  return {std::max(1, static_cast<int>(size.width() * factor)),
          std::max(1, static_cast<int>(size.height() * factor))};
}
