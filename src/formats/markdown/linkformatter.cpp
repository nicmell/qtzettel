#include "linkformatter.h"

#include "filenames.h"
#include "fileoperations.h"

#include <QDir>

using namespace Qt::StringLiterals;

QString LinkFormatter::noteLink(const LinkedNote &note, const QString &from,
                                LinkFormat format, bool fromRoot) {
  if (format == LinkFormat::Markdown) {
    const QString target =
        fromRoot
            ? u'/' + note.path
            : QDir(u'/' + parentOf(from)).relativeFilePath(u'/' + note.path);
    return markdownLink(note.title, target);
  }
  const QString fileName = nameOf(note.path);
  const QString linked =
      note.isNote ? FileNames::stemOf(fileName).toString() : fileName;
  const QString name =
      fromRoot ? u'/' + pathIn(parentOf(note.path), linked) : linked;
  return format == LinkFormat::WikiName
             ? u"[["_s + name + u"]]"_s
             : u"[["_s + name + u'|' + note.title + u"]]"_s;
}

QString LinkFormatter::markdownLink(QStringView text, QStringView target) {
  QString encoded = target.toString();
  encoded.replace(u' ', u"%20"_s);
  return u'[' + text.toString() + u"]("_s + encoded + u')';
}
