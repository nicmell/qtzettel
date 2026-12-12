#include "textvariables.h"

#include <QLocale>
#include <QRegularExpression>
#include <QRegularExpressionMatch>

#include <algorithm>
#include <array>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

QString valueOf(const QRegularExpressionMatch &match,
                const TextVariables &variables) {
  const QStringView pattern = match.capturedView(1);
  if (!pattern.isEmpty()) {
    return variables.now.toString(pattern);
  }
  const QStringView name = match.capturedView(2);
  if (name == u"title") {
    return variables.title;
  }
  if (name == u"id") {
    return variables.id;
  }
  return variables.fileName;
}

} // namespace

QString replaceVariables(QStringView text, const TextVariables &variables) {
  static const QRegularExpression variable(
      uR"(\$\$(.+?)\$\$|\$(title|id|filename)\$)"_s);
  QString replaced;
  qsizetype copied = 0;
  for (const QRegularExpressionMatch &match : variable.globalMatchView(text)) {
    replaced += text.sliced(copied, match.capturedStart() - copied);
    replaced += valueOf(match, variables);
    copied = match.capturedEnd();
  }
  replaced += text.sliced(copied);
  return replaced;
}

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
