#include "imageview.h"

#include "imageformat.h"

#include <QCoreApplication>
#include <QString>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace {

QUrl moduleFile(const QString &module, const QString &file) {
  return QUrl(u"qrc:/qt/qml/QtZettel/%1/%2"_s.arg(module, file));
}

} // namespace

FormatView imageView() {
  return {
      .formatId = imageFormatId.toString(),
      .icon = moduleFile(u"Images"_s, u"icons/image.svg"_s),
      .view = moduleFile(u"Images"_s, u"ImageView.qml"_s),
      .panels = {{.name = u"backlinks"_s,
                  .title =
                      QCoreApplication::translate("ImageView", "Backlinks"),
                  .source = moduleFile(u"Base"_s, u"BacklinksPanel.qml"_s)}},
      .configuration = {},
      .newLabel = {},
  };
}
