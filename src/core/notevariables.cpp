#include "notevariables.h"

#include <QLocale>

#include <algorithm>
#include <array>
#include <utility>

using namespace Qt::StringLiterals;

std::optional<QString> variableValue(QStringView name,
                                     const NoteVariables &note) {
  if (name.size() >= 2 && name.front() == u'$' && name.back() == u'$') {
    return note.now.toString(name.sliced(1, name.size() - 2));
  }
  const std::array<std::pair<QStringView, QString>, 6> builtIns{{
      {u"id", note.id},
      {u"title", note.title},
      {u"filename", note.fileName},
      // NOTE-15: the format of the dates of the notes list.
      {u"mdate", QLocale().toString(note.modified, u"d MMM yyyy")},
      {u"accessed", QString::number(note.openCount)},
      {u"wordcount", QString::number(note.words)},
  }};
  const auto *const builtIn = std::ranges::find(
      builtIns, name, &std::pair<QStringView, QString>::first);
  if (builtIn != builtIns.end()) {
    return builtIn->second;
  }
  const std::optional<FrontmatterValue> value = note.frontmatter.value(name);
  if (!value) {
    return std::nullopt;
  }
  return value->kind == FrontmatterValue::Kind::List
             ? value->texts.join(u", "_s)
             : value->texts.value(0);
}
