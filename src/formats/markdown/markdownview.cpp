#include "markdownview.h"

#include "markdownformat.h"

#include <QCoreApplication>
#include <QString>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace {

QUrl moduleFile(const QString &module, const QString &file) {
  return QUrl(u"qrc:/qt/qml/QtZettel/%1/%2"_s.arg(module, file));
}

QString translated(const char *text) {
  return QCoreApplication::translate("MarkdownView", text);
}

} // namespace

FormatView markdownView() {
  // tst_screens opens the tabs by their index: 0, 1 and 2.
  return {
      .formatId = MarkdownFormat().id(),
      .icon = moduleFile(u"Markdown"_s, u"icons/file-text.svg"_s),
      .view = moduleFile(u"Markdown"_s, u"NoteView.qml"_s),
      .panels =
          {{.name = u"outline"_s,
            .title = translated(QT_TRANSLATE_NOOP("MarkdownView", "Outline")),
            .source = moduleFile(u"Markdown"_s, u"OutlinePanel.qml"_s)},
           {.name = u"backlinks"_s,
            .title = translated(QT_TRANSLATE_NOOP("MarkdownView", "Backlinks")),
            .source = moduleFile(u"Base"_s, u"BacklinksPanel.qml"_s)},
           {.name = u"tags"_s,
            .title = translated(QT_TRANSLATE_NOOP("MarkdownView", "Tags")),
            .source = moduleFile(u"Markdown"_s, u"TagsPanel.qml"_s)}},
      .configuration =
          moduleFile(u"Markdown"_s, u"MarkdownConfigurationSection.qml"_s),
      .newLabel = translated(QT_TRANSLATE_NOOP("MarkdownView", "New note")),
  };
}
