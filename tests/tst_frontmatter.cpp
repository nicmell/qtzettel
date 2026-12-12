#include "frontmatter.h"
#include "markdowndocument.h"
#include "markdownparser.h"
#include "testhelpers.h"

#include <QTest>

#include <algorithm>

using namespace Qt::StringLiterals;

class tst_Frontmatter : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void brokenFrontmatterStillGivesTheBody_data();
  void brokenFrontmatterStillGivesTheBody();
  void brokenFrontmatterNamesTheErrorLine_data();
  void brokenFrontmatterNamesTheErrorLine();
  void frontmatterWithCrlfParses();
  void quotedItemKeepsItsComma();
  void changeOfOneKeyKeepsAllOtherLines_data();
  void changeOfOneKeyKeepsAllOtherLines();
};

void tst_Frontmatter::init() { QTest::failOnWarning(); }

void tst_Frontmatter::brokenFrontmatterStillGivesTheBody_data() {
  QTest::addColumn<QString>("text");
  QTest::newRow("line with no colon")
      << u"---\ntitle: Plan\nno colon here\n---\n# Budget\n"_s;
  QTest::newRow("no closing line") << u"---\ntitle: Plan\n\n# Budget\n"_s;
}

void tst_Frontmatter::brokenFrontmatterStillGivesTheBody() {
  QFETCH(QString, text);

  const MarkdownDocument document = MarkdownParser::parse(text);

  QVERIFY(std::ranges::any_of(document.blocks, [](const MarkdownBlock &block) {
    return block.type == BlockType::Heading &&
           block.inlines.value(0).text == u"Budget";
  }));
}

void tst_Frontmatter::brokenFrontmatterNamesTheErrorLine_data() {
  QTest::addColumn<QString>("text");
  QTest::addColumn<int>("line");
  QTest::newRow("line with no colon")
      << u"---\ntitle: Plan\nno colon here\n---\nText\n"_s << 2;
  QTest::newRow("no closing line") << u"---\ntitle: Plan\nText\n"_s << 0;
}

void tst_Frontmatter::brokenFrontmatterNamesTheErrorLine() {
  QFETCH(QString, text);
  QFETCH(int, line);

  QCOMPARE(Frontmatter::parse(text).errorLine().value_or(-1), line);
}

void tst_Frontmatter::frontmatterWithCrlfParses() {
  const Frontmatter frontmatter =
      Frontmatter::parse(u"---\r\ntitle: Budget\r\n---\r\nText\r\n"_s);

  QCOMPARE(frontmatter.value(u"title").value_or(FrontmatterValue()).texts,
           QStringList{u"Budget"_s});
  QCOMPARE(frontmatter.lineCount(), 3);
}

void tst_Frontmatter::quotedItemKeepsItsComma() {
  const Frontmatter frontmatter =
      Frontmatter::parse(u"---\ntags: [a, \"b, c\", 'd, e']\n---\n"_s);

  QCOMPARE(frontmatter.value(u"tags").value_or(FrontmatterValue()).texts,
           (QStringList{u"a"_s, u"b, c"_s, u"d, e"_s}));
}

void tst_Frontmatter::changeOfOneKeyKeepsAllOtherLines_data() {
  QTest::addColumn<QString>("before");
  QTest::addColumn<QString>("after");
  QTest::newRow("key with a line")
      << u"---\ntitle:   \"Budget\"\npin: false\ntags:\n  - money\n"
         "# a comment\n---\nText\n"_s
      << u"---\ntitle:   \"Budget\"\npin: true\ntags:\n  - money\n"
         "# a comment\n---\nText\n"_s;
  QTest::newRow("key with item lines")
      << u"---\npin:\n  - a\n  - b\ntitle: x\n---\n"_s
      << u"---\npin: true\ntitle: x\n---\n"_s;
  QTest::newRow("new key")
      << u"---\ntitle:   \"Budget\"\ntags: [money,  home]\n---\nText\n"_s
      << u"---\ntitle:   \"Budget\"\ntags: [money,  home]\npin: true\n---\n"
         "Text\n"_s;
  QTest::newRow("no block") << u"Text\n"_s << u"---\npin: true\n---\nText\n"_s;
}

void tst_Frontmatter::changeOfOneKeyKeepsAllOtherLines() {
  QFETCH(QString, before);
  QFETCH(QString, after);

  const auto changed =
      Frontmatter::withValue(before, {.key = u"pin"_s, .value = u"true"_s});

  QVERIFY2(changed, errorOf(changed).constData());
  QCOMPARE(*changed, after);
}

QTEST_GUILESS_MAIN(tst_Frontmatter)
#include "tst_frontmatter.moc"
