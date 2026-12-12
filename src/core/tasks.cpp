#include "tasks.h"

#include <QRegularExpression>
#include <QRegularExpressionMatch>

using namespace Qt::StringLiterals;

std::optional<QString> withTaskToggled(QStringView text, int line) {
  if (line < 0) {
    return std::nullopt;
  }
  qsizetype start = 0;
  for (int number = 0; number < line; ++number) {
    const qsizetype newline = text.indexOf(u'\n', start);
    if (newline < 0) {
      return std::nullopt;
    }
    start = newline + 1;
  }
  const qsizetype newline = text.indexOf(u'\n', start);
  const qsizetype end = newline < 0 ? text.size() : newline;
  const std::optional<qsizetype> mark =
      taskMarkIn(text.sliced(start, end - start));
  if (!mark) {
    return std::nullopt;
  }
  QString toggled = text.toString();
  const qsizetype position = start + *mark;
  toggled[position] = toggled.at(position) == u' ' ? u'x' : u' ';
  return toggled;
}

std::optional<qsizetype> taskMarkIn(QStringView line) {
  // The marks of quotes, a list marker, and the brackets of the task.
  static const QRegularExpression taskMark(
      uR"(^(?:[ \t]*>)*[ \t]*(?:[-+*]|\d{1,9}[.)])[ \t]+\[([ xX])\])"_s);
  const QRegularExpressionMatch match = taskMark.matchView(line);
  if (!match.hasMatch()) {
    return std::nullopt;
  }
  return match.capturedStart(1);
}
