#include "markdownparser.h"

#include "htmlentities.h"

#include <md4c.h>

#include <QByteArray>
#include <QByteArrayView>
#include <QChar>
#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QString>
#include <QStringView>

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

constexpr unsigned dialect = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH |
                             MD_FLAG_TASKLISTS | MD_FLAG_WIKILINKS |
                             MD_FLAG_SUPERSCRIPTS | MD_FLAG_SUBSCRIPTS |
                             MD_FLAG_FOOTNOTES | MD_FLAG_HIGHLIGHT |
                             MD_FLAG_SPOILERS | MD_FLAG_PRESERVEBLANKLINES;
constexpr qsizetype colorDigits = 6;
constexpr qsizetype minimumFence = 3;
constexpr qsizetype minimumRuleMarks = 3;
constexpr qsizetype maximumHeadingLevel = 6;

// The text that md4c reads: UTF-8 with LF line endings, with the lines of the
// frontmatter left empty, so that each line keeps its number.
class Source {
public:
  Source(QStringView text, int frontmatterLines) {
    QString lines = text.toString();
    lines.replace(u"\r\n"_s, u"\n"_s);
    lines.replace(u'\r', u'\n');
    m_bytes = lines.toUtf8();
    qsizetype bodyStart = 0;
    for (int line = 0; line < frontmatterLines; ++line) {
      const qsizetype newline = m_bytes.indexOf('\n', bodyStart);
      bodyStart = newline < 0 ? m_bytes.size() : newline + 1;
    }
    m_bytes.replace(0, bodyStart, QByteArray(frontmatterLines, '\n'));
    m_lineStarts.reserve(m_bytes.count('\n') + 1);
    m_lineStarts.append(0);
    for (qsizetype newline = m_bytes.indexOf('\n'); newline >= 0;
         newline = m_bytes.indexOf('\n', newline + 1)) {
      m_lineStarts.append(newline + 1);
    }
  }

  [[nodiscard]] const QByteArray &bytes() const { return m_bytes; }

  // The offset of `pointer` in the bytes. None for a text of md4c itself.
  [[nodiscard]] std::optional<qsizetype> offsetOf(const char *pointer) const {
    const QByteArrayView bytes(m_bytes);
    if (pointer == nullptr || std::less<>()(pointer, bytes.begin()) ||
        !std::less<>()(pointer, bytes.end())) {
      return std::nullopt;
    }
    return std::distance(bytes.begin(), pointer);
  }

  [[nodiscard]] int lineAt(qsizetype offset) const {
    const auto next = std::ranges::upper_bound(m_lineStarts, offset);
    return static_cast<int>(std::distance(m_lineStarts.begin(), next)) - 1;
  }

  // The bytes of line `number` before its line ending. Empty past the last
  // line.
  [[nodiscard]] QByteArrayView line(int number) const {
    if (number < 0 || number >= m_lineStarts.size()) {
      return {};
    }
    const qsizetype start = m_lineStarts.at(number);
    const qsizetype end = number + 1 < m_lineStarts.size()
                              ? m_lineStarts.at(number + 1) - 1
                              : m_bytes.size();
    return QByteArrayView(m_bytes).sliced(start, end - start);
  }

  // The first line from `start` on that `matches` accepts, or `start`.
  template <typename Predicate>
  [[nodiscard]] int firstLineFrom(int start, Predicate matches) const {
    for (int number = start; number < m_lineStarts.size(); ++number) {
      if (matches(line(number))) {
        return number;
      }
    }
    return start;
  }

  // The bytes of the line of `offset`, before that offset.
  [[nodiscard]] QByteArrayView lineBefore(qsizetype offset) const {
    const qsizetype start = m_lineStarts.at(lineAt(offset));
    return QByteArrayView(m_bytes).sliced(start, offset - start);
  }

private:
  QByteArray m_bytes;
  QList<qsizetype> m_lineStarts;
};

InlineNode nodeOf(InlineType type, QStringView text = {}) {
  InlineNode node;
  node.type = type;
  node.text = text.toString();
  return node;
}

QString textOf(const MD_ATTRIBUTE &attribute) {
  return QString::fromUtf8(QByteArrayView(attribute.text, attribute.size));
}

struct CodePoint {
  char32_t value = 0;
  qsizetype size = 0;
};

CodePoint codePointAt(QStringView text, qsizetype index) {
  const QChar first = text.at(index);
  if (first.isHighSurrogate() && index + 1 < text.size() &&
      text.at(index + 1).isLowSurrogate()) {
    return {.value = QChar::surrogateToUcs4(first, text.at(index + 1)),
            .size = 2};
  }
  return {.value = first.unicode(), .size = 1};
}

bool isTagCharacter(char32_t character) {
  return QChar::isLetterOrNumber(character) || QChar::isMark(character) ||
         character == U'_' || character == U'-' || character == U'/';
}

bool isSpacedTagCharacter(char32_t character) {
  return character == U' ' || isTagCharacter(character);
}

bool isAuthorCharacter(char32_t character) {
  return QChar::isLetterOrNumber(character) || QChar::isMark(character) ||
         character == U'_' || character == U'-';
}

// The end of the run of characters from `start` that `accepts` takes.
qsizetype runEnd(QStringView text, qsizetype start, bool (*accepts)(char32_t)) {
  qsizetype end = start;
  while (end < text.size()) {
    const CodePoint next = codePointAt(text, end);
    if (!accepts(next.value)) {
      break;
    }
    end += next.size;
  }
  return end;
}

bool hasLetterOrNumber(QStringView text) {
  for (qsizetype index = 0; index < text.size();) {
    const CodePoint next = codePointAt(text, index);
    if (QChar::isLetterOrNumber(next.value)) {
      return true;
    }
    index += next.size;
  }
  return false;
}

bool isColor(QStringView name) {
  return name.size() == colorDigits &&
         std::ranges::all_of(name, [](QChar character) {
           return (character >= u'0' && character <= u'9') ||
                  (character >= u'a' && character <= u'f') ||
                  (character >= u'A' && character <= u'F');
         });
}

bool isVariableName(QStringView name) {
  return !name.isEmpty() && !name.contains(u'{') && !name.contains(u'}') &&
         !name.contains(u'\n');
}

// A `#` or a `@` starts a tag or an author only at the start of the text, or
// after a space or an opening bracket.
bool isBoundary(QChar before) {
  return before.isNull() || before.isSpace() ||
         before.category() == QChar::Punctuation_Open;
}

// A node of our pass in a text, and the end of its source.
struct Match {
  InlineNode node;
  qsizetype end = 0;
};

// `#two words#`: no space after the first # or before the last one, and no
// tag character after the last one.
std::optional<Match> spacedTagAt(QStringView text, qsizetype hash) {
  const qsizetype close = text.indexOf(u'#', hash + 1);
  if (close < 0) {
    return std::nullopt;
  }
  const QStringView name = text.sliced(hash + 1, close - hash - 1);
  const bool closed = close + 1 == text.size() ||
                      !isTagCharacter(codePointAt(text, close + 1).value);
  if (name.isEmpty() || name.front() == u' ' || name.back() == u' ' ||
      !closed || !hasLetterOrNumber(name) ||
      runEnd(name, 0, isSpacedTagCharacter) != name.size()) {
    return std::nullopt;
  }
  return Match{.node = nodeOf(InlineType::Tag, name), .end = close + 1};
}

std::optional<Match> hashAt(QStringView text, qsizetype hash) {
  if (std::optional<Match> spaced = spacedTagAt(text, hash)) {
    return spaced;
  }
  const qsizetype end = runEnd(text, hash + 1, isTagCharacter);
  const QStringView name = text.sliced(hash + 1, end - hash - 1);
  if (isColor(name)) {
    return Match{
        .node = nodeOf(InlineType::ColorSample, text.sliced(hash, end - hash)),
        .end = end};
  }
  if (!hasLetterOrNumber(name)) {
    return std::nullopt;
  }
  return Match{.node = nodeOf(InlineType::Tag, name), .end = end};
}

std::optional<Match> authorAt(QStringView text, qsizetype sign) {
  const qsizetype end = runEnd(text, sign + 1, isAuthorCharacter);
  const QStringView name = text.sliced(sign + 1, end - sign - 1);
  if (!hasLetterOrNumber(name)) {
    return std::nullopt;
  }
  return Match{.node = nodeOf(InlineType::Author, name), .end = end};
}

// `${key}$` and `${$pattern$}$`.
std::optional<Match> variableAt(QStringView text, qsizetype dollar) {
  if (!text.sliced(dollar).startsWith(u"${")) {
    return std::nullopt;
  }
  const qsizetype close = text.indexOf(u"}$", dollar + 2);
  if (close < 0) {
    return std::nullopt;
  }
  const QStringView name = text.sliced(dollar + 2, close - dollar - 2);
  if (!isVariableName(name)) {
    return std::nullopt;
  }
  return Match{.node = nodeOf(InlineType::Variable, name), .end = close + 2};
}

std::optional<Match> matchAt(QStringView text, qsizetype index, QChar before) {
  const QChar character = text.at(index);
  if (character == u'$') {
    return variableAt(text, index);
  }
  if (!isBoundary(before)) {
    return std::nullopt;
  }
  if (character == u'#') {
    return hashAt(text, index);
  }
  if (character == u'@') {
    return authorAt(text, index);
  }
  return std::nullopt;
}

// The nodes of a plain text, with the tags, authors, variables and color
// samples of our pass. `before` is the character before the text, or a null
// character at the start of the content of a block.
QList<InlineNode> nodesOfText(QStringView text, QChar before) {
  QList<InlineNode> nodes;
  qsizetype plainStart = 0;
  qsizetype index = 0;
  while (index < text.size()) {
    std::optional<Match> match =
        matchAt(text, index, index == 0 ? before : text.at(index - 1));
    if (!match) {
      ++index;
      continue;
    }
    if (index > plainStart) {
      nodes.append(nodeOf(InlineType::Text,
                          text.sliced(plainStart, index - plainStart)));
    }
    nodes.append(std::move(match->node));
    index = match->end;
    plainStart = index;
  }
  if (plainStart < text.size()) {
    nodes.append(nodeOf(InlineType::Text, text.sliced(plainStart)));
  }
  return nodes;
}

// With inline math on, md4c reads `${key}$` as the formula `{key}`.
std::optional<QString> variableOfFormula(const InlineNode &formula) {
  const QStringView text = formula.text;
  if (text.size() < 2 || text.front() != u'{' || text.back() != u'}' ||
      !isVariableName(text.sliced(1, text.size() - 2))) {
    return std::nullopt;
  }
  return text.sliced(1, text.size() - 2).toString();
}

// With inline math on, md4c reads `${$pattern$}$` as the formula `pattern`
// between the texts `${` and `}$`.
bool isPatternFormula(const QList<InlineNode> &nodes, qsizetype index) {
  if (index == 0 || index + 1 >= nodes.size()) {
    return false;
  }
  const InlineNode &before = nodes.at(index - 1);
  const InlineNode &after = nodes.at(index + 1);
  return before.type == InlineType::Text && before.text.endsWith(u"${") &&
         after.type == InlineType::Text && after.text.startsWith(u"}$") &&
         isVariableName(nodes.at(index).text);
}

void markVariables(QList<InlineNode> &nodes) {
  for (qsizetype index = 0; index < nodes.size(); ++index) {
    if (nodes.at(index).type != InlineType::Math) {
      continue;
    }
    if (const std::optional<QString> name =
            variableOfFormula(nodes.at(index))) {
      nodes[index] = nodeOf(InlineType::Variable, *name);
    } else if (isPatternFormula(nodes, index)) {
      const QString pattern = u'$' + nodes.at(index).text + u'$';
      nodes[index - 1].text.chop(2);
      nodes[index + 1].text.remove(0, 2);
      nodes[index] = nodeOf(InlineType::Variable, pattern);
    }
  }
  nodes.removeIf([](const InlineNode &node) {
    return node.type == InlineType::Text && node.text.isEmpty();
  });
}

struct HtmlTag {
  // In lowercase.
  QString name;
  bool closing = false;
  // With their names in lowercase.
  QHash<QString, QString> attributes;
};

// A run of HTML: a tag, or the text between two tags.
struct HtmlPiece {
  std::optional<HtmlTag> tag = std::nullopt;
  QString text;
};

QHash<QString, QString> attributesOf(QStringView text) {
  static const QRegularExpression attribute(
      uR"re(([^\s"'=/>]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'=<>`]+)))?)re"_s);
  QHash<QString, QString> attributes;
  for (const QRegularExpressionMatch &match : attribute.globalMatchView(text)) {
    attributes.insert(match.captured(1).toLower(), match.captured(2) +
                                                       match.captured(3) +
                                                       match.captured(4));
  }
  return attributes;
}

// The tags and the texts of `html`. A comment, a declaration, a processing
// instruction, and a style or a script with its content give nothing.
QList<HtmlPiece> htmlPiecesOf(QStringView html) {
  static const QRegularExpression markup(
      uR"re(<!--.*?(?:-->|$)|<(?<raw>style|script)\b[^>]*>.*?(?:</\k<raw>\s*>|$)|<[!?][^>]*>|<(?<closing>/?)(?<name>[A-Za-z][A-Za-z0-9-]*)(?<attributes>(?:[^>"']|"[^"]*"|'[^']*')*)>)re"_s,
      QRegularExpression::DotMatchesEverythingOption |
          QRegularExpression::CaseInsensitiveOption);
  QList<HtmlPiece> pieces;
  // A text and a tag for each <, and a text after the last one.
  pieces.reserve((2 * html.count(u'<')) + 1);
  qsizetype copied = 0;
  for (const QRegularExpressionMatch &match : markup.globalMatchView(html)) {
    if (match.capturedStart() > copied) {
      pieces.append(
          {.tag = std::nullopt,
           .text =
               html.sliced(copied, match.capturedStart() - copied).toString()});
    }
    if (match.hasCaptured(u"name")) {
      pieces.append(
          {.tag = HtmlTag{.name = match.captured(u"name").toLower(),
                          .closing = match.capturedLength(u"closing") > 0,
                          .attributes =
                              attributesOf(match.capturedView(u"attributes"))},
           .text = {}});
    }
    copied = match.capturedEnd();
  }
  if (copied < html.size()) {
    pieces.append(
        {.tag = std::nullopt, .text = html.sliced(copied).toString()});
  }
  return pieces;
}

std::optional<InlineType> htmlMarkOf(QStringView name) {
  static constexpr std::array marks{
      std::pair{QStringView(u"a"), InlineType::Link},
      std::pair{QStringView(u"b"), InlineType::Strong},
      std::pair{QStringView(u"strong"), InlineType::Strong},
      std::pair{QStringView(u"i"), InlineType::Emphasis},
      std::pair{QStringView(u"em"), InlineType::Emphasis},
      std::pair{QStringView(u"u"), InlineType::Underline},
      std::pair{QStringView(u"ins"), InlineType::Underline},
      std::pair{QStringView(u"s"), InlineType::Strike},
      std::pair{QStringView(u"del"), InlineType::Strike},
      std::pair{QStringView(u"strike"), InlineType::Strike},
      std::pair{QStringView(u"sub"), InlineType::Subscript},
      std::pair{QStringView(u"sup"), InlineType::Superscript},
      std::pair{QStringView(u"mark"), InlineType::Mark},
      std::pair{QStringView(u"code"), InlineType::Code},
      std::pair{QStringView(u"kbd"), InlineType::Code},
  };
  const auto *const mark =
      std::ranges::find(marks, name, &decltype(marks)::value_type::first);
  if (mark == marks.end()) {
    return std::nullopt;
  }
  return mark->second;
}

QString withSingleSpaces(const QString &text) {
  static const QRegularExpression spaces(uR"(\s+)"_s);
  return QString(text).replace(spaces, u" "_s);
}

bool isClosingFence(QByteArrayView line, char fence) {
  qsizetype start = 0;
  while (start < line.size() &&
         (line.at(start) == ' ' || line.at(start) == '\t' ||
          line.at(start) == '>')) {
    ++start;
  }
  qsizetype end = start;
  while (end < line.size() && line.at(end) == fence) {
    ++end;
  }
  return end - start >= minimumFence && line.sliced(end).trimmed().isEmpty();
}

// `line` after the spaces and the > marks of quotes at its start.
QByteArrayView withoutQuoteMarks(QByteArrayView line) {
  qsizetype start = 0;
  while (start < line.size() &&
         (line.at(start) == ' ' || line.at(start) == '\t' ||
          line.at(start) == '>')) {
    ++start;
  }
  return line.sliced(start);
}

// `content` after a list marker such as `- `, `* ` or `1. `, or nothing when
// it has none.
QByteArrayView withoutListMarker(QByteArrayView content) {
  qsizetype end = 0;
  while (end < content.size() && content.at(end) >= '0' &&
         content.at(end) <= '9') {
    ++end;
  }
  const bool ordered = end > 0 && end < content.size() &&
                       (content.at(end) == '.' || content.at(end) == ')');
  const bool bullet = end == 0 && !content.isEmpty() &&
                      (content.front() == '-' || content.front() == '+' ||
                       content.front() == '*');
  if (!ordered && !bullet) {
    return {};
  }
  const qsizetype markerEnd = ordered ? end + 1 : 1;
  if (markerEnd < content.size() && content.at(markerEnd) != ' ' &&
      content.at(markerEnd) != '\t') {
    return {};
  }
  return content.sliced(markerEnd);
}

bool isThematicBreak(QByteArrayView content) {
  const QByteArrayView text = content.trimmed();
  if (text.isEmpty() ||
      (text.front() != '*' && text.front() != '-' && text.front() != '_')) {
    return false;
  }
  qsizetype marks = 0;
  for (const char character : text) {
    if (character == text.front()) {
      ++marks;
    } else if (character != ' ' && character != '\t') {
      return false;
    }
  }
  return marks >= minimumRuleMarks;
}

bool isRuleLine(QByteArrayView line) {
  const QByteArrayView content = withoutQuoteMarks(line);
  return isThematicBreak(content) ||
         isThematicBreak(withoutListMarker(content));
}

// A line of 1 to 6 # with nothing else but a closing sequence.
bool isEmptyHeadingLine(QByteArrayView line) {
  QByteArrayView content = withoutQuoteMarks(line);
  if (const QByteArrayView item = withoutListMarker(content); !item.isNull()) {
    content = item.trimmed();
  }
  const QByteArrayView text = content.trimmed();
  qsizetype hashes = 0;
  while (hashes < text.size() && text.at(hashes) == '#') {
    ++hashes;
  }
  return hashes > 0 && hashes <= maximumHeadingLevel &&
         (hashes == text.size() || text.at(hashes) == ' ' ||
          text.at(hashes) == '\t');
}

bool isOpeningFence(QByteArrayView line, char fence) {
  QByteArrayView content = withoutQuoteMarks(line);
  if (const QByteArrayView item = withoutListMarker(content); !item.isNull()) {
    content = item.trimmed();
  }
  return content.startsWith(QByteArray(minimumFence, fence));
}

Qt::Alignment alignmentOf(MD_BLOCK_TD_DETAIL cell) {
  switch (cell.align) {
  case MD_ALIGN_CENTER:
    return Qt::AlignHCenter;
  case MD_ALIGN_RIGHT:
    return Qt::AlignRight;
  default:
    return Qt::AlignLeft;
  }
}

bool isContainer(BlockType type) {
  return type == BlockType::Quote || type == BlockType::List ||
         type == BlockType::ListItem || type == BlockType::FootnoteDefinition;
}

bool isContentsMarker(const QList<InlineNode> &nodes) {
  return nodes.size() == 1 && nodes.first().type == InlineType::Text &&
         nodes.first().text.trimmed() == u"[TOC]";
}

// The one formula of `nodes`, which hold nothing else.
const InlineNode *onlyFormula(const QList<InlineNode> &nodes) {
  const InlineNode *formula = nullptr;
  for (const InlineNode &node : nodes) {
    if (node.type == InlineType::SoftBreak ||
        (node.type == InlineType::Text && node.text.trimmed().isEmpty())) {
      continue;
    }
    if (node.type != InlineType::Math || formula != nullptr) {
      return nullptr;
    }
    formula = &node;
  }
  return formula;
}

// Removes the spaces at the start and at the end of the content of an HTML
// block.
void trimEnds(QList<InlineNode> &nodes) {
  if (!nodes.isEmpty() && nodes.first().type == InlineType::Text) {
    QString &text = nodes.first().text;
    qsizetype start = 0;
    while (start < text.size() && text.at(start).isSpace()) {
      ++start;
    }
    text.remove(0, start);
  }
  if (!nodes.isEmpty() && nodes.last().type == InlineType::Text) {
    QString &text = nodes.last().text;
    while (!text.isEmpty() && text.back().isSpace()) {
      text.chop(1);
    }
  }
  nodes.removeIf([](const InlineNode &node) {
    return node.type == InlineType::Text && node.text.isEmpty();
  });
}

enum class Origin {
  Markdown,
  Html,
};

struct OpenInline {
  InlineNode node;
  Origin origin = Origin::Markdown;
  // Html: the name of the tag.
  QString tag;
};

// A block that md4c has entered and not yet left.
struct OpenBlock {
  MarkdownBlock block;
  // The paragraph of the text that md4c gives in a list item or a footnote
  // with no paragraph around it.
  bool implicit = false;
  bool fromHtml = false;
  // The span of the source that the texts of the block point to.
  std::optional<qsizetype> firstOffset = std::nullopt;
  qsizetype lastEnd = 0;
  // The first target of a link, an image or a footnote reference. md4c points
  // the target of a reference link into the line of its definition, so it
  // gives the line only of a block with no text.
  std::optional<qsizetype> targetOffset = std::nullopt;
  // Table: the row of the first text, 0 for the header row.
  int firstRow = 0;
  // MathBlock: the line breaks before and after the formula, which hold the
  // lines of `$$`.
  int leadingLineBreaks = 0;
  int trailingLineBreaks = 0;
  // The fence character of a fenced code block, or 0.
  char fence = 0;
  // The line ends of a code block, and those before its first text from the
  // source.
  int newlines = 0;
  int newlinesBeforeFirst = 0;
  int bodyRows = 0;
  // The line of the task mark of a list item, or of the label of a footnote.
  std::optional<int> anchorLine = std::nullopt;
  int cursorAtEntry = 0;
  bool displayMath = false;
};

// Builds the blocks from the callbacks of md4c.
class Builder {
public:
  explicit Builder(Source source) : m_source(std::move(source)) {}

  [[nodiscard]] const QByteArray &bytes() const { return m_source.bytes(); }
  [[nodiscard]] QList<MarkdownBlock> blocks() const { return m_document; }

  int enterBlock(MD_BLOCKTYPE type, void *detail) {
    switch (type) {
    case MD_BLOCK_DOC:
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
    case MD_BLOCK_FOOTNOTE_DEF_SECTION:
    case MD_BLOCK_ADMONITION:
      break;
    case MD_BLOCK_BLANK:
      m_cursor += static_cast<int>(
          static_cast<const MD_BLOCK_BLANK_DETAIL *>(detail)->line_count);
      break;
    case MD_BLOCK_TR:
      m_row.clear();
      ++m_rowIndex;
      break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
      m_cellAlignment =
          alignmentOf(*static_cast<const MD_BLOCK_TD_DETAIL *>(detail));
      m_inCell = true;
      startInlines();
      break;
    default:
      openBlock(type, detail);
      break;
    }
    return 0;
  }

  int leaveBlock(MD_BLOCKTYPE type) {
    switch (type) {
    case MD_BLOCK_DOC:
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
    case MD_BLOCK_FOOTNOTE_DEF_SECTION:
    case MD_BLOCK_ADMONITION:
    case MD_BLOCK_BLANK:
      break;
    case MD_BLOCK_TR:
      m_blocks.back().block.rows.append(m_row);
      break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
      m_row.append({.inlines = finishInlines(), .alignment = m_cellAlignment});
      m_inCell = false;
      break;
    default:
      closeImplicitParagraph();
      closeBlock();
      break;
    }
    return 0;
  }

  int enterSpan(MD_SPANTYPE type, void *detail) {
    ensureInlines();
    flushHtml();
    if (type == MD_SPAN_FOOTNOTE_REF) {
      appendFootnoteReference(
          *static_cast<const MD_SPAN_FOOTNOTE_REF_DETAIL *>(detail));
      return 0;
    }
    if (type == MD_SPAN_LATEXMATH_DISPLAY) {
      m_blocks.back().displayMath = true;
    }
    openInline(inlineTypeOf(type));
    if (const MD_ATTRIBUTE *target = targetOf(type, detail);
        target != nullptr) {
      noteTarget(target->text);
      m_inlines.back().node.target = textOf(*target);
    }
    return 0;
  }

  int leaveSpan(MD_SPANTYPE type) {
    flushHtml();
    if (type == MD_SPAN_FOOTNOTE_REF) {
      return 0;
    }
    while (m_inlines.size() > 1) {
      const bool markdown = m_inlines.back().origin == Origin::Markdown;
      closeInline();
      if (markdown) {
        break;
      }
    }
    return 0;
  }

  int readText(MD_TEXTTYPE type, const char *text, MD_SIZE size) {
    const QByteArrayView bytes(text, size);
    if (!m_blocks.empty() &&
        m_blocks.back().block.type == BlockType::CodeBlock) {
      noteSource(text, bytes.size());
      OpenBlock &code = m_blocks.back();
      code.block.text += QString::fromUtf8(bytes);
      code.newlines += static_cast<int>(bytes.count('\n'));
      return 0;
    }
    ensureInlines();
    noteSource(text, bytes.size());
    if (type == MD_TEXT_HTML) {
      m_html += QString::fromUtf8(bytes);
      return 0;
    }
    flushHtml();
    // D6: md4c gives each line break inside a formula as a space of its own.
    const bool formulaLineBreak =
        type == MD_TEXT_LATEXMATH && bytes == " " && !m_source.offsetOf(text);
    appendTextOf(type, formulaLineBreak ? u"\n"_s : QString::fromUtf8(bytes));
    return 0;
  }

private:
  static InlineType inlineTypeOf(MD_SPANTYPE type) {
    switch (type) {
    case MD_SPAN_EM:
      return InlineType::Emphasis;
    case MD_SPAN_STRONG:
      return InlineType::Strong;
    case MD_SPAN_A:
      return InlineType::Link;
    case MD_SPAN_IMG:
      return InlineType::Image;
    case MD_SPAN_CODE:
      return InlineType::Code;
    case MD_SPAN_INS:
    case MD_SPAN_U:
      return InlineType::Underline;
    case MD_SPAN_DEL:
      return InlineType::Strike;
    case MD_SPAN_LATEXMATH:
    case MD_SPAN_LATEXMATH_DISPLAY:
      return InlineType::Math;
    case MD_SPAN_WIKILINK:
      return InlineType::WikiLink;
    case MD_SPAN_SPOILER:
      return InlineType::Spoiler;
    case MD_SPAN_SUPERSCRIPT:
      return InlineType::Superscript;
    case MD_SPAN_SUBSCRIPT:
      return InlineType::Subscript;
    case MD_SPAN_FOOTNOTE_REF:
      return InlineType::FootnoteReference;
    case MD_SPAN_MARK:
      return InlineType::Mark;
    }
    return InlineType::Text;
  }

  // The href of a link, the source of an image or the target of a wiki link.
  static const MD_ATTRIBUTE *targetOf(MD_SPANTYPE type, void *detail) {
    if (type == MD_SPAN_A) {
      return &static_cast<const MD_SPAN_A_DETAIL *>(detail)->href;
    }
    if (type == MD_SPAN_IMG) {
      return &static_cast<const MD_SPAN_IMG_DETAIL *>(detail)->src;
    }
    if (type == MD_SPAN_WIKILINK) {
      return &static_cast<const MD_SPAN_WIKILINK_DETAIL *>(detail)->target;
    }
    return nullptr;
  }

  void openBlock(MD_BLOCKTYPE type, void *detail) {
    closeImplicitParagraph();
    OpenBlock open;
    open.cursorAtEntry = m_cursor;
    MarkdownBlock &block = open.block;
    switch (type) {
    case MD_BLOCK_QUOTE:
      block.type = BlockType::Quote;
      break;
    case MD_BLOCK_UL:
      block.type = BlockType::List;
      break;
    case MD_BLOCK_OL:
      block.type = BlockType::List;
      block.ordered = true;
      block.start = static_cast<int>(
          static_cast<const MD_BLOCK_OL_DETAIL *>(detail)->start);
      break;
    case MD_BLOCK_LI:
      readListItem(open, *static_cast<const MD_BLOCK_LI_DETAIL *>(detail));
      break;
    case MD_BLOCK_HR:
      block.type = BlockType::Rule;
      break;
    case MD_BLOCK_H:
      block.type = BlockType::Heading;
      block.level = static_cast<int>(
          static_cast<const MD_BLOCK_H_DETAIL *>(detail)->level);
      break;
    case MD_BLOCK_CODE:
      readCodeBlock(open, *static_cast<const MD_BLOCK_CODE_DETAIL *>(detail));
      break;
    case MD_BLOCK_HTML:
      open.fromHtml = true;
      break;
    case MD_BLOCK_TABLE:
      block.type = BlockType::Table;
      m_rowIndex = -1;
      open.bodyRows = static_cast<int>(
          static_cast<const MD_BLOCK_TABLE_DETAIL *>(detail)->body_row_count);
      break;
    case MD_BLOCK_FOOTNOTE_DEF:
      readFootnote(open,
                   *static_cast<const MD_BLOCK_FOOTNOTE_DEF_DETAIL *>(detail));
      break;
    default:
      break;
    }
    const bool hasInlines =
        type == MD_BLOCK_H || type == MD_BLOCK_P || type == MD_BLOCK_HTML;
    m_blocks.push_back(std::move(open));
    if (hasInlines) {
      startInlines();
    }
  }

  void readListItem(OpenBlock &open, MD_BLOCK_LI_DETAIL item) const {
    open.block.type = BlockType::ListItem;
    if (item.is_task == 0) {
      return;
    }
    open.block.task = item.task_mark == ' ' ? TaskState::Open : TaskState::Done;
    open.anchorLine = m_source.lineAt(item.task_mark_offset);
  }

  // An indented code block has no fence character and no language.
  static void readCodeBlock(OpenBlock &open,
                            const MD_BLOCK_CODE_DETAIL &detail) {
    open.block.type = BlockType::CodeBlock;
    open.block.language = textOf(detail.lang);
    open.fence = detail.fence_char;
  }

  void readFootnote(OpenBlock &open,
                    const MD_BLOCK_FOOTNOTE_DEF_DETAIL &footnote) const {
    open.block.type = BlockType::FootnoteDefinition;
    open.block.number = static_cast<int>(footnote.id);
    open.block.label = textOf(footnote.label);
    if (const std::optional<qsizetype> label =
            m_source.offsetOf(footnote.label.text)) {
      open.anchorLine = m_source.lineAt(*label);
    }
  }

  void closeBlock() {
    const BlockType type = m_blocks.back().block.type;
    if (type == BlockType::Heading || type == BlockType::Paragraph) {
      // The HTML that is left needs the block on the stack.
      QList<InlineNode> inlines = finishInlines();
      m_blocks.back().block.inlines = std::move(inlines);
    }
    OpenBlock open = std::move(m_blocks.back());
    m_blocks.pop_back();
    const bool kept = settle(open);
    setLines(open);
    if (kept) {
      QList<MarkdownBlock> &siblings =
          m_blocks.empty() ? m_document : m_blocks.back().block.children;
      siblings.append(std::move(open.block));
    }
  }

  // Changes a paragraph into the block that its content makes. False for an
  // HTML block with no content, which goes away.
  static bool settle(OpenBlock &open) {
    MarkdownBlock &block = open.block;
    if (open.fromHtml) {
      trimEnds(block.inlines);
      return !block.inlines.isEmpty();
    }
    if (block.type != BlockType::Paragraph) {
      return true;
    }
    if (isContentsMarker(block.inlines)) {
      block.type = BlockType::Contents;
      block.inlines.clear();
    } else if (const InlineNode *formula = onlyFormula(block.inlines);
               open.displayMath && formula != nullptr) {
      block.type = BlockType::MathBlock;
      const QString &text = formula->text;
      block.text = text.trimmed();
      const qsizetype start =
          block.text.isEmpty() ? 0 : text.indexOf(block.text);
      open.leadingLineBreaks =
          static_cast<int>(QStringView(text).first(start).count(u'\n'));
      open.trailingLineBreaks = static_cast<int>(
          QStringView(text).sliced(start + block.text.size()).count(u'\n'));
      block.inlines.clear();
    }
    return true;
  }

  void setLines(OpenBlock &open) {
    if (isContainer(open.block.type)) {
      setContainerLines(open);
    } else if (open.block.type == BlockType::CodeBlock) {
      setCodeLines(open);
    } else {
      setLeafLines(open);
    }
    m_cursor = std::max(m_cursor, open.block.lastLine + 1);
  }

  static void setContainerLines(OpenBlock &open) {
    MarkdownBlock &block = open.block;
    if (block.children.isEmpty()) {
      block.firstLine = open.anchorLine.value_or(open.cursorAtEntry);
      block.lastLine = block.firstLine;
      return;
    }
    block.firstLine =
        std::min(block.children.constFirst().firstLine,
                 open.anchorLine.value_or(std::numeric_limits<int>::max()));
    block.lastLine = block.children.constLast().lastLine;
  }

  void setCodeLines(OpenBlock &open) const {
    MarkdownBlock &block = open.block;
    const int fenceLines = open.fence == 0 ? 0 : 1;
    const int contentStart =
        open.firstOffset
            ? m_source.lineAt(*open.firstOffset) - open.newlinesBeforeFirst
            : fenceLineFromCursor(open.fence) + fenceLines;
    block.firstLine = contentStart - fenceLines;
    block.lastLine =
        std::max(block.firstLine, contentStart + open.newlines - 1);
    if (open.fence != 0 &&
        isClosingFence(m_source.line(block.lastLine + 1), open.fence)) {
      ++block.lastLine;
    }
    if (block.text.endsWith(u'\n')) {
      block.text.chop(1);
    }
  }

  void setLeafLines(OpenBlock &open) const {
    MarkdownBlock &block = open.block;
    if (!open.firstOffset) {
      block.firstLine = open.targetOffset ? m_source.lineAt(*open.targetOffset)
                                          : markerLineFromCursor(block.type);
      block.lastLine = block.firstLine;
      return;
    }
    block.firstLine = m_source.lineAt(*open.firstOffset);
    block.lastLine = m_source.lineAt(open.lastEnd - 1);
    if (block.type == BlockType::Table) {
      // Above a body row stand the header row and the delimiter row.
      block.firstLine -= open.firstRow == 0 ? 0 : open.firstRow + 1;
      block.lastLine = block.firstLine + 1 + open.bodyRows;
    } else if (block.type == BlockType::Heading &&
               !m_source.lineBefore(*open.firstOffset).contains('#')) {
      // The line of `===` or `---` under the text.
      ++block.lastLine;
    } else if (block.type == BlockType::MathBlock) {
      block.firstLine -= open.leadingLineBreaks;
      block.lastLine += open.trailingLineBreaks;
    }
  }

  // The line of a block with no text. md4c reports no line for a reference
  // definition or a footnote definition, so the cursor can stand above it.
  [[nodiscard]] int markerLineFromCursor(BlockType type) const {
    if (type == BlockType::Rule) {
      return m_source.firstLineFrom(m_cursor, isRuleLine);
    }
    if (type == BlockType::Heading) {
      return m_source.firstLineFrom(m_cursor, isEmptyHeadingLine);
    }
    return m_cursor;
  }

  [[nodiscard]] int fenceLineFromCursor(char fence) const {
    if (fence == 0) {
      return m_cursor;
    }
    return m_source.firstLineFrom(m_cursor, [fence](QByteArrayView line) {
      return isOpeningFence(line, fence);
    });
  }

  // Records the span of the source of the innermost block.
  void noteSource(const char *text, qsizetype size) {
    const std::optional<qsizetype> offset = m_source.offsetOf(text);
    if (!offset || m_blocks.empty()) {
      return;
    }
    OpenBlock &open = m_blocks.back();
    if (!open.firstOffset || *offset < *open.firstOffset) {
      open.firstOffset = offset;
      open.newlinesBeforeFirst = open.newlines;
      open.firstRow = m_rowIndex;
    }
    open.lastEnd = std::max(open.lastEnd, *offset + size);
  }

  // Records the target of a link, an image or a footnote reference of the
  // innermost block.
  void noteTarget(const char *target) {
    const std::optional<qsizetype> offset = m_source.offsetOf(target);
    if (!offset || m_blocks.empty()) {
      return;
    }
    OpenBlock &open = m_blocks.back();
    if (!open.targetOffset || *offset < *open.targetOffset) {
      open.targetOffset = offset;
    }
  }

  void startInlines() {
    m_inlines = {OpenInline{}};
    m_previous = QChar();
  }

  QList<InlineNode> finishInlines() {
    flushHtml();
    while (m_inlines.size() > 1) {
      closeInline();
    }
    QList<InlineNode> nodes;
    if (!m_inlines.empty()) {
      nodes = std::move(m_inlines.front().node.children);
    }
    m_inlines.clear();
    markVariables(nodes);
    return nodes;
  }

  // Opens a paragraph for a text in a list item or in a footnote.
  void ensureInlines() {
    if (m_inCell || !m_inlines.empty()) {
      return;
    }
    OpenBlock open;
    open.implicit = true;
    open.cursorAtEntry = m_cursor;
    m_blocks.push_back(std::move(open));
    startInlines();
  }

  void closeImplicitParagraph() {
    if (!m_blocks.empty() && m_blocks.back().implicit) {
      closeBlock();
    }
  }

  void openInline(InlineType type, Origin origin = Origin::Markdown,
                  const QString &tag = {}) {
    m_inlines.push_back({.node = nodeOf(type), .origin = origin, .tag = tag});
  }

  void closeInline() {
    OpenInline open = std::move(m_inlines.back());
    m_inlines.pop_back();
    markVariables(open.node.children);
    appendNode(std::move(open.node));
  }

  void appendNode(InlineNode node) {
    QList<InlineNode> &children = m_inlines.back().node.children;
    if (node.type == InlineType::Text && !children.isEmpty() &&
        children.last().type == InlineType::Text) {
      children.last().text += node.text;
      return;
    }
    children.append(std::move(node));
  }

  void appendFootnoteReference(const MD_SPAN_FOOTNOTE_REF_DETAIL &reference) {
    noteTarget(reference.label.text);
    InlineNode node = nodeOf(InlineType::FootnoteReference);
    node.target = textOf(reference.label);
    node.number = static_cast<int>(reference.id);
    appendNode(std::move(node));
  }

  void appendTextOf(MD_TEXTTYPE type, const QString &text) {
    switch (type) {
    case MD_TEXT_NORMAL:
      appendPlain(text);
      break;
    case MD_TEXT_NULLCHAR:
      appendText(QString(QChar::ReplacementCharacter));
      break;
    case MD_TEXT_BR:
      appendBreak(InlineType::HardBreak);
      break;
    case MD_TEXT_SOFTBR:
      appendBreak(InlineType::SoftBreak);
      break;
    case MD_TEXT_ENTITY:
      appendText(decodeEntities(text));
      break;
    case MD_TEXT_LATEXMATH:
      m_inlines.back().node.text += text;
      m_previous = text.back();
      break;
    default:
      appendText(text);
      break;
    }
  }

  // TAG-07: no tags, authors, variables or colors in code. None in a link or
  // an image either: a tag there would be a link inside a link, and the text
  // of a wiki link with no label is its target.
  [[nodiscard]] bool isInCodeOrLink() const {
    return std::ranges::any_of(m_inlines, [](const OpenInline &open) {
      const InlineType type = open.node.type;
      return type == InlineType::Code || type == InlineType::Link ||
             type == InlineType::WikiLink || type == InlineType::Image;
    });
  }

  void appendPlain(const QString &text) {
    if (text.isEmpty()) {
      return;
    }
    if (isInCodeOrLink()) {
      appendText(text);
      return;
    }
    for (InlineNode &node : nodesOfText(text, m_previous)) {
      appendNode(std::move(node));
    }
    m_previous = text.back();
  }

  void appendText(const QString &text) {
    if (text.isEmpty()) {
      return;
    }
    appendNode(nodeOf(InlineType::Text, text));
    m_previous = text.back();
  }

  void appendBreak(InlineType type) {
    appendNode(nodeOf(type));
    m_previous = u'\n';
  }

  // Reads the HTML that md4c gave since the last call.
  void flushHtml() {
    if (m_html.isEmpty()) {
      return;
    }
    const QString html = std::exchange(m_html, {});
    const bool block = !m_blocks.empty() && m_blocks.back().fromHtml;
    const QList<HtmlPiece> pieces = htmlPiecesOf(html);
    for (const HtmlPiece &piece : pieces) {
      if (piece.tag) {
        applyTag(*piece.tag);
      } else {
        appendPlain(
            decodeEntities(block ? withSingleSpaces(piece.text) : piece.text));
      }
    }
  }

  void applyTag(const HtmlTag &tag) {
    if (tag.name == u"br" || tag.name == u"img") {
      if (!tag.closing) {
        appendEmptyElement(tag);
      }
      return;
    }
    const std::optional<InlineType> type = htmlMarkOf(tag.name);
    if (!type) {
      return;
    }
    if (tag.closing) {
      closeHtmlInline(tag.name);
      return;
    }
    openInline(*type, Origin::Html, tag.name);
    m_inlines.back().node.target = tag.attributes.value(u"href"_s);
  }

  // Closes the open tag `name`, if it is inside the innermost mark of md4c.
  void closeHtmlInline(const QString &name) {
    for (std::size_t index = m_inlines.size() - 1; index > 0; --index) {
      const OpenInline &open = m_inlines.at(index);
      if (open.origin == Origin::Markdown) {
        return;
      }
      if (open.tag == name) {
        while (m_inlines.size() > index) {
          closeInline();
        }
        return;
      }
    }
  }

  void appendEmptyElement(const HtmlTag &tag) {
    if (tag.name == u"br") {
      appendBreak(InlineType::HardBreak);
      return;
    }
    InlineNode image = nodeOf(InlineType::Image);
    image.target = tag.attributes.value(u"src"_s);
    image.width = tag.attributes.value(u"width"_s).toInt();
    if (const QString alt = decodeEntities(tag.attributes.value(u"alt"_s));
        !alt.isEmpty()) {
      image.children.append(nodeOf(InlineType::Text, alt));
    }
    appendNode(std::move(image));
  }

  Source m_source;
  // The open blocks, the innermost last.
  std::vector<OpenBlock> m_blocks;
  QList<MarkdownBlock> m_document;
  // The open inline nodes of the current block or table cell, its root first.
  std::vector<OpenInline> m_inlines;
  QList<TableCell> m_row;
  // The row of the open table, 0 for the header row.
  int m_rowIndex = -1;
  Qt::Alignment m_cellAlignment = Qt::AlignLeft;
  bool m_inCell = false;
  QString m_html;
  // The last character of the inline content, for the start of a tag.
  QChar m_previous;
  // The first line after the last block, for a block that has no text.
  int m_cursor = 0;
};

} // namespace

MarkdownDocument MarkdownParser::parse(QStringView text,
                                       InlineMath inlineMath) {
  MarkdownDocument document;
  document.frontmatter = Frontmatter::parse(text);
  Builder builder(Source(text, document.frontmatter.lineCount()));
  // md4c fixes the signatures of the callbacks.
  // NOLINTBEGIN(bugprone-easily-swappable-parameters)
  const MD_PARSER parser{
      .abi_version = 0,
      .flags = inlineMath == InlineMath::On ? dialect | MD_FLAG_LATEXMATHSPANS
                                            : dialect,
      .enter_block =
          [](MD_BLOCKTYPE blockType, void *detail, void *userdata) {
            return static_cast<Builder *>(userdata)->enterBlock(blockType,
                                                                detail);
          },
      .leave_block =
          [](MD_BLOCKTYPE blockType, void *, void *userdata) {
            return static_cast<Builder *>(userdata)->leaveBlock(blockType);
          },
      .enter_span =
          [](MD_SPANTYPE spanType, void *detail, void *userdata) {
            return static_cast<Builder *>(userdata)->enterSpan(spanType,
                                                               detail);
          },
      .leave_span =
          [](MD_SPANTYPE spanType, void *, void *userdata) {
            return static_cast<Builder *>(userdata)->leaveSpan(spanType);
          },
      .text =
          [](MD_TEXTTYPE textType, const MD_CHAR *piece, MD_SIZE size,
             void *userdata) {
            return static_cast<Builder *>(userdata)->readText(textType, piece,
                                                              size);
          },
      .debug_log = nullptr,
      .syntax = nullptr,
  };
  // NOLINTEND(bugprone-easily-swappable-parameters)
  // md_parse() fails only when memory runs out. The blocks that it gave before
  // stay.
  std::ignore =
      md_parse(builder.bytes().constData(),
               static_cast<MD_SIZE>(builder.bytes().size()), &parser, &builder);
  document.blocks = builder.blocks();
  return document;
}
