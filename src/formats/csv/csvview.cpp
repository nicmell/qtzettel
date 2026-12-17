#include "csvview.h"

#include "csvdocumentformat.h"

#include <QCoreApplication>
#include <QString>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace {

QUrl moduleFile(const QString &module, const QString &file) {
  return QUrl(u"qrc:/qt/qml/QtZettel/%1/%2"_s.arg(module, file));
}

} // namespace

FormatView csvView() {
  return {
      .formatId = CsvDocumentFormat().id(),
      .icon = moduleFile(u"Csv"_s, u"icons/table.svg"_s),
      .view = moduleFile(u"Csv"_s, u"CsvView.qml"_s),
      .panels = {{.name = u"backlinks"_s,
                  .title = QCoreApplication::translate("CsvView", "Backlinks"),
                  .source = moduleFile(u"Base"_s, u"BacklinksPanel.qml"_s)}},
      .configuration = {},
      .newLabel = QCoreApplication::translate("CsvView", "New table"),
  };
}
