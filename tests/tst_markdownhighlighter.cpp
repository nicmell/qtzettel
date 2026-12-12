#include "markdownhighlighter.h"

#include <QColor>
#include <QFont>
#include <QList>
#include <QObject>
#include <QRgb>
#include <QString>
#include <QTest>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

constexpr QRgb secondary = 0xff606060;
constexpr QRgb mark = 0xfff1c21b;

// A document with its highlighter.
class Highlighted {
public:
  explicit Highlighted(const QString &text) {
    m_document.setPlainText(text);
    m_highlighter.setSecondaryColor(QColor::fromRgba(secondary));
    m_highlighter.setMarkColor(QColor::fromRgba(mark));
    m_highlighter.setDocument(&m_document);
    m_highlighter.rehighlight();
  }

  void insert(int line, const QString &text) {
    QTextCursor cursor(m_document.findBlockByNumber(line));
    cursor.insertText(text);
  }

  [[nodiscard]] QList<QTextLayout::FormatRange> formatsOf(int line) const {
    return m_document.findBlockByNumber(line).layout()->formats();
  }

  // True when `test` holds for a format of `line`.
  template <typename Test>
  [[nodiscard]] bool hasFormat(int line, Test test) const {
    const QList<QTextLayout::FormatRange> ranges = formatsOf(line);
    return std::ranges::any_of(ranges, test);
  }

private:
  QTextDocument m_document;
  MarkdownHighlighter m_highlighter;
};

bool isUnderlined(const QTextLayout::FormatRange &range) {
  return range.format.underlineStyle() != QTextCharFormat::NoUnderline;
}

bool isSecondary(const QTextLayout::FormatRange &range) {
  return range.format.foreground().color().rgba() == secondary;
}

bool isBold(const QTextLayout::FormatRange &range) {
  return range.format.fontWeight() == QFont::Bold;
}

} // namespace

class tst_MarkdownHighlighter : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void brokenFrontmatterLineIsMarked();
  void twoTrailingSpacesAreMarked();
  void oneTrailingSpaceIsNotMarked();
  void headingLineInCodeHasNoHeadingFormat();
  void commentHasTheCommentFormat();
  void fenceTypedBelowAnUnclosedBlockClosesIt();
};

void tst_MarkdownHighlighter::init() { QTest::failOnWarning(); }

void tst_MarkdownHighlighter::brokenFrontmatterLineIsMarked() {
  const Highlighted note(u"---\ntitle: Plan\nno key here\n---\n# Plan\n"_s);

  QTRY_VERIFY(note.hasFormat(2, isUnderlined));
  QVERIFY(!note.hasFormat(1, isUnderlined));
}

void tst_MarkdownHighlighter::twoTrailingSpacesAreMarked() {
  const Highlighted note(u"First line  \nSecond line\n"_s);

  QVERIFY(note.hasFormat(0, [](const QTextLayout::FormatRange &range) {
    return range.start == 10 && range.length == 2 &&
           range.format.background().color().rgba() == mark;
  }));
}

void tst_MarkdownHighlighter::oneTrailingSpaceIsNotMarked() {
  const Highlighted note(u"One space \nSecond line\n"_s);

  QVERIFY(!note.hasFormat(0, [](const QTextLayout::FormatRange &range) {
    return range.format.hasProperty(QTextFormat::BackgroundBrush);
  }));
}

void tst_MarkdownHighlighter::headingLineInCodeHasNoHeadingFormat() {
  const Highlighted note(u"```\n# x\n```\n\n# y\n"_s);

  QVERIFY(!note.hasFormat(1, isBold));
  QVERIFY(note.hasFormat(4, isBold));
}

void tst_MarkdownHighlighter::commentHasTheCommentFormat() {
  const Highlighted note(u"Text <!-- note --> more\n"_s);

  QVERIFY(note.hasFormat(0, [](const QTextLayout::FormatRange &range) {
    return range.start == 5 && range.length == 13 &&
           range.format.foreground().color().rgba() == secondary;
  }));
}

void tst_MarkdownHighlighter::fenceTypedBelowAnUnclosedBlockClosesIt() {
  Highlighted note(u"---\ntitle: Plan\nauthor: Nick\n\nText\n"_s);
  QVERIFY(!note.hasFormat(2, isSecondary));

  note.insert(3, u"---\n"_s);

  QTRY_VERIFY(note.hasFormat(2, isSecondary));
}

QTEST_MAIN(tst_MarkdownHighlighter)
#include "tst_markdownhighlighter.moc"
