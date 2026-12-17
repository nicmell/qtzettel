#include "pdfview.h"

#include "pdfformat.h"

#include <QCoreApplication>
#include <QString>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace {

QUrl moduleFile(const QString &module, const QString &file) {
  return QUrl(u"qrc:/qt/qml/QtZettel/%1/%2"_s.arg(module, file));
}

} // namespace

FormatView pdfView() {
  return {
      .formatId = pdfFormatId.toString(),
      .icon = moduleFile(u"Pdf"_s, u"icons/file-pdf.svg"_s),
      .view = moduleFile(u"Pdf"_s, u"PdfView.qml"_s),
      .panels = {{.name = u"pdfOutline"_s,
                  .title = QCoreApplication::translate("PdfView", "Outline"),
                  .source = moduleFile(u"Pdf"_s, u"PdfOutlinePanel.qml"_s)},
                 {.name = u"pdfPages"_s,
                  .title = QCoreApplication::translate("PdfView", "Pages"),
                  .source = moduleFile(u"Pdf"_s, u"PdfPagesPanel.qml"_s)},
                 {.name = u"backlinks"_s,
                  .title = QCoreApplication::translate("PdfView", "Backlinks"),
                  .source = moduleFile(u"Base"_s, u"BacklinksPanel.qml"_s)}},
      .configuration = {},
      .newLabel = {},
  };
}
