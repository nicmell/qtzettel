#include "textops.h"

#include <QObject>
#include <QString>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

QString applied(const QString &text, const TextChange &change) {
  QString result = text;
  result.replace(change.start, change.length, change.text);
  return result;
}

QString selectedIn(const QString &text, TextRange selection) {
  return text.sliced(selection.start, selection.end - selection.start);
}

} // namespace

class tst_TextOps : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void boldWrapsTheSelection();
  void headingReplacesTheOldMarker();
  void tickAllLeavesCodeBlocksAlone();
  void indentKeepsTheSelection();
};

void tst_TextOps::init() { QTest::failOnWarning(); }

void tst_TextOps::boldWrapsTheSelection() {
  const QString text = u"one two three\n"_s;

  const TextChange change =
      TextOps::wrap(text, {.start = 4, .end = 7}, u"**", u"**");

  const QString result = applied(text, change);
  QCOMPARE(result, u"one **two** three\n"_s);
  QCOMPARE(selectedIn(result, change.selection), u"two"_s);
}

void tst_TextOps::headingReplacesTheOldMarker() {
  const QString text = u"# Title\nBody\n"_s;

  const TextChange change =
      TextOps::setHeading(text, {.start = 3, .end = 3}, 2);

  QCOMPARE(applied(text, change), u"## Title\nBody\n"_s);
}

void tst_TextOps::tickAllLeavesCodeBlocksAlone() {
  const QString text = u"- [ ] one\n```\n- [ ] code\n```\n- [ ] two\n"_s;

  const auto change = TextOps::setAllTasks(text, {}, true);

  QVERIFY(change);
  QCOMPARE(applied(text, *change),
           u"- [x] one\n```\n- [ ] code\n```\n- [x] two\n"_s);
}

void tst_TextOps::indentKeepsTheSelection() {
  const QString text = u"a\nb\nc\nd\n"_s;

  const TextChange change = TextOps::indent(text, {.start = 0, .end = 5});

  const QString result = applied(text, change);
  QCOMPARE(result, u"    a\n    b\n    c\nd\n"_s);
  QCOMPARE(selectedIn(result, change.selection), u"    a\n    b\n    c"_s);
}

QTEST_GUILESS_MAIN(tst_TextOps)
#include "tst_textops.moc"
