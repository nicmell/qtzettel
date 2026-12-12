#pragma once

#include <QChar>
#include <QRegularExpression>
#include <QString>
#include <QStringView>

#include <optional>

// The part of a text from `start` to before `end`.
struct TextRange {
  qsizetype start = 0;
  qsizetype end = 0;
};

// One edit of a text: the part that it replaces, the new text of that part,
// and the selection after the edit.
struct TextChange {
  qsizetype start = 0;
  qsizetype length = 0;
  QString text;
  TextRange selection;
};

// The line of three or more ` or ~ that opens a fenced code block.
struct CodeFence {
  QChar mark;
  qsizetype length = 0;
};

enum class ListKind {
  Bullet,
  Ordered,
};

// The edits of the toolbar of edit mode. Each function takes the text, with LF
// line endings, and the selection, and gives one edit.
class TextOps {
public:
  TextOps() = delete;

  // TB-04: `before` and `after` around the selection, which stays selected.
  static TextChange wrap(QStringView text, TextRange selection,
                         QStringView before, QStringView after);
  // The lines of the selection between two fences of a code block.
  static TextChange wrapInCodeBlock(QStringView text, TextRange selection);
  // Each line of the selection a heading of `level`, from 1 to 6, or no
  // heading for 0. The marker goes at the start of the line.
  static TextChange setHeading(QStringView text, TextRange selection,
                               int level);
  // A quote mark on each line of the selection, or none when each has one.
  static TextChange toggleQuote(QStringView text, TextRange selection);
  // Each line of the selection an item of a list of `kind`, or no item when
  // each is one already.
  static TextChange toggleList(QStringView text, TextRange selection,
                               ListKind kind);
  // A task mark on each line of the selection, or none when each has one.
  static TextChange toggleTask(QStringView text, TextRange selection);
  // Ticks or unticks each task outside code blocks. None when no task
  // changes.
  static std::optional<TextChange> setAllTasks(QStringView text,
                                               TextRange selection, bool done);
  // Enter at the end of a list item: the next item, with the next number or a
  // new task mark. On an item with no text, Enter drops its marker. None for
  // a cursor that is not at the end of a list item.
  static std::optional<TextChange> continueList(QStringView text,
                                                qsizetype cursor);
  static TextChange indent(QStringView text, TextRange selection);
  static TextChange outdent(QStringView text, TextRange selection);
  // `inserted` in place of the selection, with the cursor after it.
  static TextChange insert(QStringView text, TextRange selection,
                           QStringView inserted);
  // Each match of `pattern` with a length, as `replacement` writes it. None
  // when nothing matches.
  static std::optional<TextChange> replaceAll(QStringView text,
                                              const QRegularExpression &pattern,
                                              QStringView replacement);
  // A table of two columns, on lines of its own.
  static TextChange insertTable(QStringView text, TextRange selection);

  // The fence that `line` opens, or none.
  static std::optional<CodeFence> codeFenceOf(QStringView line);
  // True when `line` closes the code block that `fence` opened.
  static bool closesCodeBlock(QStringView line, CodeFence fence);
};
