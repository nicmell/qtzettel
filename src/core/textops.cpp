#include "textops.h"

#include "tasks.h"

#include <QList>
#include <QRegularExpression>
#include <QRegularExpressionMatch>

#include <algorithm>
#include <functional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr qsizetype indentWidth = 4;

qsizetype lineStartOf(QStringView text, qsizetype position) {
  return position == 0 ? 0 : text.lastIndexOf(u'\n', position - 1) + 1;
}

qsizetype lineEndOf(QStringView text, qsizetype position) {
  const qsizetype end = text.indexOf(u'\n', position);
  return end < 0 ? text.size() : end;
}

// The lines that hold `selection`, with no line ending after the last one. A
// selection that ends at the start of a line leaves that line out.
TextRange linesOf(QStringView text, TextRange selection) {
  qsizetype end = selection.end;
  if (end > selection.start && text.at(end - 1) == u'\n') {
    --end;
  }
  return {.start = lineStartOf(text, selection.start),
          .end = lineEndOf(text, end)};
}

// The new start of a line: how many characters it drops at its start, and the
// text that takes their place.
struct LineStart {
  qsizetype removed = 0;
  QString added;
};

using LineEdit = std::function<LineStart(QStringView line)>;

// An edit of the start of each line of a selection. The selection follows its
// text, and a selection that starts at the start of a line keeps starting
// there.
class LineEditing {
public:
  LineEditing(QStringView text, TextRange selection)
      : m_text(text), m_selection(selection), m_lines(linesOf(text, selection)),
        m_moved(selection) {}

  TextChange run(const LineEdit &edit) {
    qsizetype start = m_lines.start;
    while (true) {
      const qsizetype end = std::min(lineEndOf(m_text, start), m_lines.end);
      editLine({.start = start, .end = end},
               edit(m_text.sliced(start, end - start)));
      if (end >= m_lines.end) {
        break;
      }
      m_result += u'\n';
      start = end + 1;
    }
    if (!m_endMoved) {
      m_moved.end = m_selection.end + m_shift;
    }
    return {.start = m_lines.start,
            .length = m_lines.end - m_lines.start,
            .text = m_result,
            .selection = m_moved};
  }

private:
  void editLine(TextRange line, const LineStart &change) {
    const qsizetype newStart = line.start + m_shift;
    const auto moved = [&](qsizetype position) {
      return newStart + change.added.size() +
             std::max<qsizetype>(0, position - line.start - change.removed);
    };
    const bool spans = m_selection.end > m_selection.start;
    if (!m_startMoved && m_selection.start <= line.end) {
      m_moved.start = spans && m_selection.start == line.start
                          ? newStart
                          : moved(m_selection.start);
      m_startMoved = true;
    }
    if (!m_endMoved && m_selection.end >= line.start &&
        m_selection.end <= line.end) {
      m_moved.end = moved(m_selection.end);
      m_endMoved = true;
    }
    m_result += change.added;
    m_result += m_text.sliced(line.start + change.removed,
                              line.end - line.start - change.removed);
    m_shift += change.added.size() - change.removed;
  }

  QStringView m_text;
  TextRange m_selection;
  TextRange m_lines;
  TextRange m_moved;
  QString m_result;
  qsizetype m_shift = 0;
  bool m_startMoved = false;
  bool m_endMoved = false;
};

// The spaces and tabs at the start of `line`.
QStringView leadingSpaceOf(QStringView line) {
  qsizetype end = 0;
  while (end < line.size() && (line.at(end) == u' ' || line.at(end) == u'\t')) {
    ++end;
  }
  return line.sliced(0, end);
}

// The lines of the selection that hold more than spaces.
QList<QStringView> filledLinesOf(QStringView text, TextRange selection) {
  const TextRange lines = linesOf(text, selection);
  QList<QStringView> filled;
  for (const QStringView line :
       qTokenize(text.sliced(lines.start, lines.end - lines.start), u'\n')) {
    if (!line.trimmed().isEmpty()) {
      filled.append(line);
    }
  }
  return filled;
}

const QRegularExpression &headingMarker() {
  static const QRegularExpression marker(uR"(^ {0,3}#{1,6}(?:[ \t]+|$))"_s);
  return marker;
}

const QRegularExpression &quoteMarker() {
  static const QRegularExpression marker(u"^ {0,3}> ?"_s);
  return marker;
}

// The indent, the marker and the spaces after it of a list item.
const QRegularExpression &listMarker() {
  static const QRegularExpression marker(
      uR"(^([ \t]*)(?:([-+*])|(\d{1,9})([.)]))([ \t]+))"_s);
  return marker;
}

bool isItemOf(QStringView line, ListKind kind) {
  const QRegularExpressionMatch match = listMarker().matchView(line);
  return match.hasMatch() &&
         match.hasCaptured(kind == ListKind::Bullet ? 2 : 3);
}

// The brackets of the task mark of `line` and the spaces after them.
std::optional<TextRange> taskMarkerIn(QStringView line) {
  const std::optional<qsizetype> mark = taskMarkIn(line);
  if (!mark) {
    return std::nullopt;
  }
  qsizetype end = *mark + 2;
  while (end < line.size() && (line.at(end) == u' ' || line.at(end) == u'\t')) {
    ++end;
  }
  return TextRange{.start = *mark - 1, .end = end};
}

// The fenced code blocks of a text, line by line.
class CodeBlocks {
public:
  // True when `line`, the line after the one before, is a fence or inside a
  // code block.
  bool holds(QStringView line) {
    if (m_fence) {
      if (TextOps::closesCodeBlock(line, *m_fence)) {
        m_fence.reset();
      }
      return true;
    }
    m_fence = TextOps::codeFenceOf(line);
    return m_fence.has_value();
  }

private:
  std::optional<CodeFence> m_fence;
};

} // namespace

TextChange TextOps::wrap(QStringView text, TextRange selection,
                         QStringView before, QStringView after) {
  const qsizetype length = selection.end - selection.start;
  const qsizetype start = selection.start + before.size();
  return {.start = selection.start,
          .length = length,
          .text =
              before.toString() + text.sliced(selection.start, length) + after,
          .selection = {.start = start, .end = start + length}};
}

TextChange TextOps::wrapInCodeBlock(QStringView text, TextRange selection) {
  const TextRange lines = linesOf(text, selection);
  const QStringView body = text.sliced(lines.start, lines.end - lines.start);
  const qsizetype start = lines.start + 4;
  return {.start = lines.start,
          .length = body.size(),
          .text = u"```\n"_s + body + u"\n```"_s,
          .selection = {.start = start, .end = start + body.size()}};
}

TextChange TextOps::setHeading(QStringView text, TextRange selection,
                               int level) {
  const QString marker = level > 0 ? QString(level, u'#') + u' ' : QString();
  return LineEditing(text, selection).run([&marker](QStringView line) {
    return LineStart{.removed =
                         headingMarker().matchView(line).capturedLength(),
                     .added = marker};
  });
}

TextChange TextOps::toggleQuote(QStringView text, TextRange selection) {
  const QList<QStringView> filled = filledLinesOf(text, selection);
  const bool quoted =
      !filled.isEmpty() && std::ranges::all_of(filled, [](QStringView line) {
        return quoteMarker().matchView(line).hasMatch();
      });
  return LineEditing(text, selection).run([quoted](QStringView line) {
    return quoted
               ? LineStart{.removed =
                               quoteMarker().matchView(line).capturedLength(),
                           .added = {}}
               : LineStart{.removed = 0, .added = u"> "_s};
  });
}

TextChange TextOps::toggleList(QStringView text, TextRange selection,
                               ListKind kind) {
  const QList<QStringView> filled = filledLinesOf(text, selection);
  const bool listed = !filled.isEmpty() &&
                      std::ranges::all_of(filled, [kind](QStringView line) {
                        return isItemOf(line, kind);
                      });
  int number = 0;
  return LineEditing(text, selection)
      .run([listed, kind, &number](QStringView line) {
        if (line.trimmed().isEmpty()) {
          return LineStart{.removed = 0, .added = {}};
        }
        const QRegularExpressionMatch match = listMarker().matchView(line);
        const QString indent = leadingSpaceOf(line).toString();
        if (listed) {
          return LineStart{.removed = match.capturedLength(), .added = indent};
        }
        const QString marker = kind == ListKind::Bullet
                                   ? u"- "_s
                                   : QString::number(++number) + u". "_s;
        return LineStart{.removed = match.hasMatch() ? match.capturedLength()
                                                     : indent.size(),
                         .added = indent + marker};
      });
}

TextChange TextOps::toggleTask(QStringView text, TextRange selection) {
  const QList<QStringView> filled = filledLinesOf(text, selection);
  const bool tasks =
      !filled.isEmpty() && std::ranges::all_of(filled, [](QStringView line) {
        return taskMarkIn(line).has_value();
      });
  return LineEditing(text, selection).run([tasks](QStringView line) {
    if (line.trimmed().isEmpty()) {
      return LineStart{.removed = 0, .added = {}};
    }
    const std::optional<TextRange> marker = taskMarkerIn(line);
    if (tasks && marker) {
      return LineStart{.removed = marker->end,
                       .added = line.sliced(0, marker->start).toString()};
    }
    if (marker) {
      return LineStart{.removed = 0, .added = {}};
    }
    const QRegularExpressionMatch item = listMarker().matchView(line);
    if (item.hasMatch()) {
      return LineStart{.removed = item.capturedLength(),
                       .added = item.captured(0) + u"[ ] "_s};
    }
    const QStringView indent = leadingSpaceOf(line);
    return LineStart{.removed = indent.size(), .added = indent + u"- [ ] "_s};
  });
}

std::optional<TextChange> TextOps::setAllTasks(QStringView text,
                                               TextRange selection, bool done) {
  QString changed = text.toString();
  TextRange lines{.start = -1, .end = -1};
  CodeBlocks code;
  qsizetype start = 0;
  for (const QStringView line : qTokenize(text, u'\n')) {
    const std::optional<qsizetype> mark =
        code.holds(line) ? std::nullopt : taskMarkIn(line);
    if (mark && (line.at(*mark) != u' ') != done) {
      changed[start + *mark] = done ? u'x' : u' ';
      lines.start = lines.start < 0 ? start : lines.start;
      lines.end = start + line.size();
    }
    start += line.size() + 1;
  }
  if (lines.start < 0) {
    return std::nullopt;
  }
  return TextChange{.start = lines.start,
                    .length = lines.end - lines.start,
                    .text =
                        changed.sliced(lines.start, lines.end - lines.start),
                    .selection = selection};
}

std::optional<TextChange> TextOps::continueList(QStringView text,
                                                qsizetype cursor) {
  const qsizetype lineStart = lineStartOf(text, cursor);
  const qsizetype lineEnd = lineEndOf(text, cursor);
  if (cursor != lineEnd) {
    return std::nullopt;
  }
  const QStringView line = text.sliced(lineStart, lineEnd - lineStart);
  const QRegularExpressionMatch item = listMarker().matchView(line);
  if (!item.hasMatch()) {
    return std::nullopt;
  }
  const std::optional<TextRange> task = taskMarkerIn(line);
  const qsizetype markers = task ? task->end : item.capturedLength();
  if (markers == line.size()) {
    return TextChange{.start = lineStart,
                      .length = line.size(),
                      .text = {},
                      .selection = {.start = lineStart, .end = lineStart}};
  }
  const QString marker =
      item.hasCaptured(2) ? item.captured(2)
                          : QString::number(item.captured(3).toLongLong() + 1) +
                                item.captured(4);
  const QString next = u'\n' + item.captured(1) + marker + item.captured(5) +
                       (task ? u"[ ] "_s : QString());
  const qsizetype end = cursor + next.size();
  return TextChange{.start = cursor,
                    .length = 0,
                    .text = next,
                    .selection = {.start = end, .end = end}};
}

TextChange TextOps::indent(QStringView text, TextRange selection) {
  return LineEditing(text, selection).run([](QStringView line) {
    return LineStart{.removed = 0,
                     .added = line.isEmpty() ? QString()
                                             : QString(indentWidth, u' ')};
  });
}

TextChange TextOps::outdent(QStringView text, TextRange selection) {
  return LineEditing(text, selection).run([](QStringView line) {
    if (line.startsWith(u'\t')) {
      return LineStart{.removed = 1, .added = {}};
    }
    qsizetype spaces = 0;
    while (spaces < std::min(indentWidth, line.size()) &&
           line.at(spaces) == u' ') {
      ++spaces;
    }
    return LineStart{.removed = spaces, .added = {}};
  });
}

TextChange TextOps::insert(QStringView text, TextRange selection,
                           QStringView inserted) {
  Q_UNUSED(text)
  const qsizetype end = selection.start + inserted.size();
  return {.start = selection.start,
          .length = selection.end - selection.start,
          .text = inserted.toString(),
          .selection = {.start = end, .end = end}};
}

std::optional<TextChange> TextOps::replaceAll(QStringView text,
                                              const QRegularExpression &pattern,
                                              QStringView replacement) {
  if (!pattern.isValid() || pattern.pattern().isEmpty()) {
    return std::nullopt;
  }
  TextRange replaced{.start = -1, .end = -1};
  QString result;
  for (const QRegularExpressionMatch &match : pattern.globalMatchView(text)) {
    if (match.capturedLength() == 0) {
      continue;
    }
    if (replaced.start < 0) {
      replaced.start = match.capturedStart();
    } else {
      result += text.sliced(replaced.end, match.capturedStart() - replaced.end);
    }
    result += replacement;
    replaced.end = match.capturedEnd();
  }
  if (replaced.start < 0) {
    return std::nullopt;
  }
  const qsizetype end = replaced.start + result.size();
  return TextChange{.start = replaced.start,
                    .length = replaced.end - replaced.start,
                    .text = result,
                    .selection = {.start = end, .end = end}};
}

TextChange TextOps::insertTable(QStringView text, TextRange selection) {
  const QString before = lineStartOf(text, selection.start) == selection.start
                             ? QString()
                             : u"\n"_s;
  const QString after =
      lineEndOf(text, selection.end) == selection.end ? QString() : u"\n"_s;
  const QString table = before + u"|  |  |\n| --- | --- |\n|  |  |"_s + after;
  // In the first cell.
  const qsizetype cell = selection.start + before.size() + 2;
  return {.start = selection.start,
          .length = selection.end - selection.start,
          .text = table,
          .selection = {.start = cell, .end = cell}};
}

std::optional<CodeFence> TextOps::codeFenceOf(QStringView line) {
  constexpr qsizetype maxIndent = 3;
  constexpr qsizetype minLength = 3;
  qsizetype start = 0;
  while (start < line.size() && line.at(start) == u' ') {
    ++start;
  }
  if (start > maxIndent || start == line.size() ||
      (line.at(start) != u'`' && line.at(start) != u'~')) {
    return std::nullopt;
  }
  const QChar mark = line.at(start);
  qsizetype end = start;
  while (end < line.size() && line.at(end) == mark) {
    ++end;
  }
  // The info string of a fence of backticks holds no backtick.
  if (end - start < minLength ||
      (mark == u'`' && line.sliced(end).contains(u'`'))) {
    return std::nullopt;
  }
  return CodeFence{.mark = mark, .length = end - start};
}

bool TextOps::closesCodeBlock(QStringView line, CodeFence fence) {
  const std::optional<CodeFence> closing = codeFenceOf(line);
  return closing && closing->mark == fence.mark &&
         closing->length >= fence.length &&
         line.trimmed().size() == closing->length;
}
