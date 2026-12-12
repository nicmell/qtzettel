#include "markdowndocument.h"
#include "markdownparser.h"

#include <QTest>

#include <algorithm>
#include <ranges>

using namespace Qt::StringLiterals;

namespace {

// The blocks of `document`, each before its children.
QList<const MarkdownBlock *> blocksOf(const MarkdownDocument &document) {
  QList<const MarkdownBlock *> pending;
  pending.reserve(document.blocks.size());
  for (const MarkdownBlock &block : std::views::reverse(document.blocks)) {
    pending.append(&block);
  }
  QList<const MarkdownBlock *> blocks;
  while (!pending.isEmpty()) {
    const MarkdownBlock *block = pending.takeLast();
    blocks.append(block);
    for (const MarkdownBlock &child : std::views::reverse(block->children)) {
      pending.append(&child);
    }
  }
  return blocks;
}

QList<const InlineNode *> pointersTo(const QList<InlineNode> &nodes) {
  QList<const InlineNode *> pointers;
  pointers.reserve(nodes.size());
  for (const InlineNode &node : nodes) {
    pointers.append(&node);
  }
  return pointers;
}

// The nodes of `roots` and below them, each before its children.
QList<const InlineNode *> treeOf(const QList<const InlineNode *> &roots) {
  QList<const InlineNode *> pending(roots.crbegin(), roots.crend());
  QList<const InlineNode *> nodes;
  while (!pending.isEmpty()) {
    const InlineNode *node = pending.takeLast();
    nodes.append(node);
    for (const InlineNode &child : std::views::reverse(node->children)) {
      pending.append(&child);
    }
  }
  return nodes;
}

// The inline nodes of `document`, with those of its table cells.
QList<const InlineNode *> nodesOf(const MarkdownDocument &document) {
  QList<const InlineNode *> roots;
  const QList<const MarkdownBlock *> blocks = blocksOf(document);
  for (const MarkdownBlock *block : blocks) {
    roots.append(pointersTo(block->inlines));
    for (const QList<TableCell> &row : block->rows) {
      for (const TableCell &cell : row) {
        roots.append(pointersTo(cell.inlines));
      }
    }
  }
  return treeOf(roots);
}

// The text of the Text nodes of `nodes` and below them.
QString plainTextOf(const QList<InlineNode> &nodes) {
  QString text;
  const QList<const InlineNode *> tree = treeOf(pointersTo(nodes));
  for (const InlineNode *node : tree) {
    if (node->type == InlineType::Text) {
      text += node->text;
    }
  }
  return text;
}

// The text of each node of `type`, with the text below it.
QStringList contentsOf(const MarkdownDocument &document, InlineType type) {
  QStringList contents;
  const QList<const InlineNode *> nodes = nodesOf(document);
  for (const InlineNode *node : nodes) {
    if (node->type == type) {
      contents.append(node->text + plainTextOf(node->children));
    }
  }
  return contents;
}

// One line for each block that has inline nodes.
QString textOf(const MarkdownDocument &document) {
  QStringList lines;
  const QList<const MarkdownBlock *> blocks = blocksOf(document);
  for (const MarkdownBlock *block : blocks) {
    if (!block->inlines.isEmpty()) {
      lines.append(plainTextOf(block->inlines));
    }
  }
  return lines.join(u'\n');
}

QList<BlockType> typesOf(const MarkdownDocument &document) {
  const QList<const MarkdownBlock *> blocks = blocksOf(document);
  QList<BlockType> types;
  types.reserve(blocks.size());
  for (const MarkdownBlock *block : blocks) {
    types.append(block->type);
  }
  return types;
}

} // namespace

class tst_MarkdownParser : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void tagInCodeIsNotATag();
  void escapedHashIsNotATag();
  void tagWithSpacesIsOneTag();
  void hexColorIsNotATag();
  void emailIsNotAnAuthor();
  void amountsAreNotMathWithInlineMathOff();
  void oneTildeIsSubscriptAndTwoAreStrike();
  void pipesGiveASpoiler();
  void htmlCommentGivesNothing_data();
  void htmlCommentGivesNothing();
  void unknownHtmlTagKeepsItsText();
  void inlineHtmlTagGivesItsMark();
  void entityInTextIsDecoded();
  void blockLinesMatchTheSource_data();
  void blockLinesMatchTheSource();
  void variableIsNotAFormula_data();
  void variableIsNotAFormula();
  void headingLinkIsNotATag();
  void tocAloneIsAContentsMarker();
  void displayFormulaAloneIsAMathBlock();
  void mathBlockKeepsItsLineBreaks();
  void styleBlockGivesNoTag_data();
  void styleBlockGivesNoTag();
};

void tst_MarkdownParser::init() { QTest::failOnWarning(); }

void tst_MarkdownParser::tagInCodeIsNotATag() {
  const MarkdownDocument document = MarkdownParser::parse(
      u"```\n#travel\n```\n\nSee `#money` and #home.\n"_s);

  QCOMPARE(contentsOf(document, InlineType::Tag), QStringList{u"home"_s});
}

void tst_MarkdownParser::escapedHashIsNotATag() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"Item \\#money and #home\n"_s);

  QCOMPARE(contentsOf(document, InlineType::Tag), QStringList{u"home"_s});
}

void tst_MarkdownParser::tagWithSpacesIsOneTag() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"Start the #reading list# today\n"_s);

  QCOMPARE(contentsOf(document, InlineType::Tag),
           QStringList{u"reading list"_s});
}

void tst_MarkdownParser::hexColorIsNotATag() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"Paint it #3A7BD5 for #home\n"_s);

  QCOMPARE(contentsOf(document, InlineType::Tag), QStringList{u"home"_s});
  QCOMPARE(contentsOf(document, InlineType::ColorSample),
           QStringList{u"#3A7BD5"_s});
}

void tst_MarkdownParser::emailIsNotAnAuthor() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"Write to a@b.com or ask @anna\n"_s);

  QCOMPARE(contentsOf(document, InlineType::Author), QStringList{u"anna"_s});
}

void tst_MarkdownParser::amountsAreNotMathWithInlineMathOff() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"Between $ 5 and $ 6.\n"_s, InlineMath::Off);

  QCOMPARE(contentsOf(document, InlineType::Math), QStringList());
  QCOMPARE(textOf(document), u"Between $ 5 and $ 6."_s);
}

void tst_MarkdownParser::oneTildeIsSubscriptAndTwoAreStrike() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"H~2~O, ~~old~~ price\n"_s);

  QCOMPARE(contentsOf(document, InlineType::Subscript), QStringList{u"2"_s});
  QCOMPARE(contentsOf(document, InlineType::Strike), QStringList{u"old"_s});
}

void tst_MarkdownParser::pipesGiveASpoiler() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"It ends ||well||.\n"_s);

  QCOMPARE(contentsOf(document, InlineType::Spoiler), QStringList{u"well"_s});
}

void tst_MarkdownParser::htmlCommentGivesNothing_data() {
  QTest::addColumn<QString>("text");
  QTest::addColumn<QString>("shown");
  QTest::newRow("block") << u"<!-- note to self -->\n\nText\n"_s << u"Text"_s;
  QTest::newRow("in a line")
      << u"Text <!-- note\nto self --> more\n"_s << u"Text  more"_s;
}

void tst_MarkdownParser::htmlCommentGivesNothing() {
  QFETCH(QString, text);
  QFETCH(QString, shown);

  QCOMPARE(textOf(MarkdownParser::parse(text)), shown);
}

void tst_MarkdownParser::unknownHtmlTagKeepsItsText() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"<font color=\"red\">text</font>\n"_s);

  QCOMPARE(textOf(document), u"text"_s);
}

void tst_MarkdownParser::inlineHtmlTagGivesItsMark() {
  const MarkdownDocument document = MarkdownParser::parse(u"x<sup>2</sup>\n"_s);

  QCOMPARE(contentsOf(document, InlineType::Superscript), QStringList{u"2"_s});
  QCOMPARE(textOf(document), u"x2"_s);
}

void tst_MarkdownParser::entityInTextIsDecoded() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"A &amp; B &#233;t&#xE9; &copy;\n"_s);

  QCOMPARE(textOf(document), u"A & B \u00e9t\u00e9 &copy;"_s);
}

void tst_MarkdownParser::blockLinesMatchTheSource_data() {
  QTest::addColumn<QString>("text");
  QTest::addColumn<BlockType>("type");
  QTest::addColumn<int>("firstLine");
  QTest::addColumn<int>("lastLine");
  QTest::newRow("after the frontmatter")
      << u"---\ntitle: x\n---\nLine one\nline two\n"_s << BlockType::Paragraph
      << 3 << 4;
  QTest::newRow("code block with its fences")
      << u"Text\n\n```\n\ncode\n```\n"_s << BlockType::CodeBlock << 2 << 5;
  QTest::newRow("underlined heading")
      << u"Title\n=====\n"_s << BlockType::Heading << 0 << 1;
  QTest::newRow("table with an empty row")
      << u"| a |\n|---|\n| 1 |\n|   |\n"_s << BlockType::Table << 0 << 3;
  QTest::newRow("rule after a table")
      << u"| a |\n|---|\n| 1 |\n|   |\n***\n"_s << BlockType::Rule << 4 << 4;
  QTest::newRow("reference link in a task")
      << u"[spec]: https://example.com\n\n- [ ] Read the [spec][spec]\n"_s
      << BlockType::ListItem << 2 << 2;
  QTest::newRow("reference image in a heading")
      << u"[1]: http://x/logo.png\n\n# Head ![logo][1]\n"_s
      << BlockType::Heading << 2 << 2;
  QTest::newRow("rule after a link definition")
      << u"[1]: http://x\n***\n"_s << BlockType::Rule << 1 << 1;
  QTest::newRow("rule after a footnote")
      << u"Text[^1]\n\n[^1]: note\n\n***\n"_s << BlockType::Rule << 4 << 4;
  QTest::newRow("table with an empty header")
      << u"| |\n|---|\n| 1 |\n"_s << BlockType::Table << 0 << 2;
  QTest::newRow("math block")
      << u"$$\nx^2\n$$\n"_s << BlockType::MathBlock << 0 << 2;
}

void tst_MarkdownParser::blockLinesMatchTheSource() {
  QFETCH(QString, text);
  QFETCH(BlockType, type);
  QFETCH(int, firstLine);
  QFETCH(int, lastLine);

  const MarkdownDocument document = MarkdownParser::parse(text);
  const QList<const MarkdownBlock *> blocks = blocksOf(document);
  const auto block =
      std::ranges::find_if(blocks, [type](const MarkdownBlock *candidate) {
        return candidate->type == type;
      });

  QVERIFY(block != blocks.end());
  QCOMPARE((*block)->firstLine, firstLine);
  QCOMPARE((*block)->lastLine, lastLine);
}

void tst_MarkdownParser::variableIsNotAFormula_data() {
  QTest::addColumn<QString>("text");
  QTest::addColumn<InlineMath>("inlineMath");
  QTest::addColumn<QString>("variable");
  QTest::newRow("key") << u"By ${author}$.\n"_s << InlineMath::On
                       << u"author"_s;
  QTest::newRow("date pattern")
      << u"On ${$yyyy-MM-dd$}$.\n"_s << InlineMath::On << u"$yyyy-MM-dd$"_s;
  QTest::newRow("key with inline math off")
      << u"By ${author}$.\n"_s << InlineMath::Off << u"author"_s;
}

void tst_MarkdownParser::variableIsNotAFormula() {
  QFETCH(QString, text);
  QFETCH(InlineMath, inlineMath);
  QFETCH(QString, variable);

  const MarkdownDocument document = MarkdownParser::parse(text, inlineMath);

  QCOMPARE(contentsOf(document, InlineType::Variable), QStringList{variable});
  QCOMPARE(contentsOf(document, InlineType::Math), QStringList());
}

void tst_MarkdownParser::headingLinkIsNotATag() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"Go to [[#Plans]]\n"_s);

  QCOMPARE(contentsOf(document, InlineType::Tag), QStringList());
  QCOMPARE(contentsOf(document, InlineType::WikiLink),
           QStringList{u"#Plans"_s});
}

void tst_MarkdownParser::tocAloneIsAContentsMarker() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"[TOC]\n\n# Plans\n"_s);

  QCOMPARE(typesOf(document),
           (QList<BlockType>{BlockType::Contents, BlockType::Heading}));
}

void tst_MarkdownParser::mathBlockKeepsItsLineBreaks() {
  const MarkdownDocument document =
      MarkdownParser::parse(u"$$\na = 1\nb = 2\n$$\n"_s);

  QCOMPARE(document.blocks.value(0).text, u"a = 1\nb = 2"_s);
}

void tst_MarkdownParser::styleBlockGivesNoTag_data() {
  QTest::addColumn<QString>("text");
  QTest::newRow("style")
      << u"<style>\n.a { color: #fff; }\n</style>\n\nText\n"_s;
  QTest::newRow("script")
      << u"<script>\nconst color = \" #fff\";\n</script>\n\nText\n"_s;
}

void tst_MarkdownParser::styleBlockGivesNoTag() {
  QFETCH(QString, text);

  const MarkdownDocument document = MarkdownParser::parse(text);

  QCOMPARE(contentsOf(document, InlineType::Tag), QStringList());
  QCOMPARE(textOf(document), u"Text"_s);
}

void tst_MarkdownParser::displayFormulaAloneIsAMathBlock() {
  const MarkdownDocument document = MarkdownParser::parse(u"$$\nx^2\n$$\n"_s);

  QCOMPARE(typesOf(document), QList<BlockType>{BlockType::MathBlock});
  QCOMPARE(document.blocks.value(0).text, u"x^2"_s);
}

QTEST_GUILESS_MAIN(tst_MarkdownParser)
#include "tst_markdownparser.moc"
