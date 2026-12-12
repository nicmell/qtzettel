#include "markdownhighlighter.h"

#include "frontmatter.h"

#include <QFont>
#include <QList>
#include <QMetaObject>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QRegularExpressionMatchIterator>
#include <QStringView>
#include <QTextBlock>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// What a block tells the block after it: nothing open,
constexpr int normalState = 0;
// an HTML comment,
constexpr int commentState = 1;
// or a fenced code block: from this state, plus twice the length of the
// fence, plus 1 for a fence of tildes.
constexpr int codeState = 16;

// A line of ``` or ~~~ that opens or closes a code block.
struct Fence {
  int length = 0;
  bool tilde = false;
};

std::optional<Fence> fenceOf(QStringView line) {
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
  return Fence{.length = static_cast<int>(end - start), .tilde = mark == u'~'};
}

int stateOf(Fence fence) {
  return codeState + (2 * fence.length) + (fence.tilde ? 1 : 0);
}

// True when `line` closes the code block of `state`: the mark of its fence, at
// least as many times, and nothing else.
bool closes(QStringView line, int state) {
  const std::optional<Fence> fence = fenceOf(line);
  return fence && stateOf(*fence) % 2 == state % 2 &&
         fence->length >= (state - codeState) / 2 &&
         line.trimmed().size() == fence->length;
}

int headingLevelOf(QStringView line) {
  static const QRegularExpression heading(u"^ {0,3}(#{1,6})(?:[ \\t]|$)"_s);
  const QRegularExpressionMatch match = heading.matchView(line);
  return match.hasMatch() ? static_cast<int>(match.capturedLength(1)) : 0;
}

const QRegularExpression &codeSpanPattern() {
  static const QRegularExpression pattern(u"(`+)(?!`).*?(?<!`)\\1(?!`)"_s);
  return pattern;
}

const QRegularExpression &linkPattern() {
  static const QRegularExpression pattern(
      u"\\[\\[[^\\]]+\\]\\]|!?\\[[^\\]]*\\]\\([^)]*\\)"_s);
  return pattern;
}

const QRegularExpression &strongPattern() {
  static const QRegularExpression pattern(
      u"(\\*\\*|__)(?=\\S).+?(?<=\\S)\\1"_s);
  return pattern;
}

const QRegularExpression &emphasisPattern() {
  static const QRegularExpression pattern(
      u"(?<![*\\w])\\*(?![\\s*]).+?(?<![\\s*])\\*(?![*\\w])|"
      "(?<![_\\w])_(?![\\s_]).+?(?<![\\s_])_(?![_\\w])"_s);
  return pattern;
}

// The tags and the authors of the viewer, which start at the start of a line,
// after a space or after an opening bracket. A # with six hex digits is a
// color.
const QRegularExpression &tagPattern() {
  static const QRegularExpression pattern(
      u"(?<![^\\s\\p{Ps}])#(?! )[\\p{L}\\p{N}\\p{M}_/ -]+(?<! )#"
      "(?![\\p{L}\\p{N}\\p{M}_/-])|"
      "(?<![^\\s\\p{Ps}])#(?![0-9A-Fa-f]{6}(?![\\p{L}\\p{N}\\p{M}_/-]))"
      "[\\p{L}\\p{N}\\p{M}_/-]*[\\p{L}\\p{N}][\\p{L}\\p{N}\\p{M}_/-]*|"
      "(?<![^\\s\\p{Ps}])@[\\p{L}\\p{N}\\p{M}_-]*[\\p{L}\\p{N}]"
      "[\\p{L}\\p{N}\\p{M}_-]*"_s);
  return pattern;
}

// True when [start, end) overlaps no range of `taken`.
bool isFree(const QList<std::pair<qsizetype, qsizetype>> &taken,
            qsizetype start, qsizetype end) {
  return std::ranges::none_of(
      taken, [start, end](std::pair<qsizetype, qsizetype> range) {
        return start < range.second && range.first < end;
      });
}

} // namespace

struct MarkdownHighlighter::InlineLine {
  QStringView text;
  qsizetype from = 0;
  // The parts with a format that keeps other formats out: code spans,
  // comments and links.
  QList<std::pair<qsizetype, qsizetype>> taken;
};

MarkdownHighlighter::MarkdownHighlighter(QObject *parent)
    : QSyntaxHighlighter(parent) {}

QQuickTextDocument *MarkdownHighlighter::textDocument() const {
  return m_textDocument;
}

void MarkdownHighlighter::setTextDocument(QQuickTextDocument *document) {
  if (document == m_textDocument) {
    return;
  }
  m_textDocument = document;
  setDocument(document != nullptr ? document->textDocument() : nullptr);
  Q_EMIT textDocumentChanged();
}

bool MarkdownHighlighter::coloring() const { return m_coloring; }

void MarkdownHighlighter::setColoring(bool colors) {
  if (colors == m_coloring) {
    return;
  }
  m_coloring = colors;
  requestRehighlight();
  Q_EMIT coloringChanged();
}

QColor MarkdownHighlighter::linkColor() const { return m_linkColor; }

void MarkdownHighlighter::setLinkColor(const QColor &color) {
  setColor(m_linkColor, color);
}

QColor MarkdownHighlighter::strongColor() const { return m_strongColor; }

void MarkdownHighlighter::setStrongColor(const QColor &color) {
  setColor(m_strongColor, color);
}

QColor MarkdownHighlighter::emphasisColor() const { return m_emphasisColor; }

void MarkdownHighlighter::setEmphasisColor(const QColor &color) {
  setColor(m_emphasisColor, color);
}

QColor MarkdownHighlighter::codeColor() const { return m_codeColor; }

void MarkdownHighlighter::setCodeColor(const QColor &color) {
  setColor(m_codeColor, color);
}

QColor MarkdownHighlighter::secondaryColor() const { return m_secondaryColor; }

void MarkdownHighlighter::setSecondaryColor(const QColor &color) {
  setColor(m_secondaryColor, color);
}

QColor MarkdownHighlighter::errorColor() const { return m_errorColor; }

void MarkdownHighlighter::setErrorColor(const QColor &color) {
  setColor(m_errorColor, color);
}

QColor MarkdownHighlighter::markColor() const { return m_markColor; }

void MarkdownHighlighter::setMarkColor(const QColor &color) {
  setColor(m_markColor, color);
}

void MarkdownHighlighter::highlightBlock(const QString &text) {
  setCurrentBlockState(normalState);
  watch(document());
  const int line = currentBlock().blockNumber();
  if (line == 0) {
    findFrontmatter();
  }
  if (!m_coloring) {
    return;
  }
  // FM-03 and EDIT-10: the error line of a block with no closing line is its
  // first line.
  if (line < m_frontmatter.count || m_frontmatter.errorLine == line) {
    if (line < m_frontmatter.count) {
      setFormat(0, static_cast<int>(text.size()), colored(m_secondaryColor));
    }
    if (m_frontmatter.errorLine == line) {
      QTextCharFormat error;
      error.setUnderlineStyle(QTextCharFormat::SingleUnderline);
      error.setUnderlineColor(m_errorColor);
      addFormat(0, text.size(), error);
    }
    return;
  }
  const int previous = std::max(previousBlockState(), normalState);
  if (previous >= codeState) {
    setFormat(0, static_cast<int>(text.size()), codeFormat());
    if (!closes(text, previous)) {
      setCurrentBlockState(previous);
    }
    return;
  }
  highlightLine(text, previous);
}

void MarkdownHighlighter::highlightLine(const QString &text, int previous) {
  qsizetype from = 0;
  if (previous == commentState) {
    const qsizetype close = text.indexOf(u"-->"_s);
    from = close < 0 ? text.size() : close + 3;
    setFormat(0, static_cast<int>(from), colored(m_secondaryColor));
    if (close < 0) {
      setCurrentBlockState(commentState);
      return;
    }
  }
  if (from == 0) {
    if (const std::optional<Fence> fence = fenceOf(text)) {
      setFormat(0, static_cast<int>(text.size()), codeFormat());
      setCurrentBlockState(stateOf(*fence));
      return;
    }
    if (const int level = headingLevelOf(text); level > 0) {
      setFormat(0, static_cast<int>(text.size()), headingFormat(level));
    }
  }
  highlightInline(text, from);
  highlightBreak(text);
}

void MarkdownHighlighter::highlightInline(const QString &text, qsizetype from) {
  InlineLine line{.text = text, .from = from, .taken = {}};
  if (text.contains(u'`')) {
    applyPattern(line, codeSpanPattern(), codeFormat(), true);
  }
  highlightComments(line);
  if (text.contains(u'[')) {
    applyPattern(line, linkPattern(), colored(m_linkColor), true);
  }
  if (text.contains(u'*') || text.contains(u'_')) {
    QTextCharFormat strong = colored(m_strongColor);
    strong.setFontWeight(QFont::Bold);
    applyPattern(line, strongPattern(), strong, false);
    QTextCharFormat emphasis = colored(m_emphasisColor);
    emphasis.setFontItalic(true);
    applyPattern(line, emphasisPattern(), emphasis, false);
  }
  if (text.contains(u'#') || text.contains(u'@')) {
    applyPattern(line, tagPattern(), colored(m_linkColor), false);
  }
}

void MarkdownHighlighter::applyPattern(InlineLine &line,
                                       const QRegularExpression &pattern,
                                       const QTextCharFormat &format,
                                       bool takes) {
  QRegularExpressionMatchIterator matches =
      pattern.globalMatchView(line.text, line.from);
  while (matches.hasNext()) {
    const QRegularExpressionMatch match = matches.next();
    if (!isFree(line.taken, match.capturedStart(), match.capturedEnd())) {
      continue;
    }
    addFormat(match.capturedStart(), match.capturedLength(), format);
    if (takes) {
      line.taken.append({match.capturedStart(), match.capturedEnd()});
    }
  }
}

// EDIT-09
void MarkdownHighlighter::highlightComments(InlineLine &line) {
  for (qsizetype open = line.text.indexOf(u"<!--"_s, line.from); open >= 0;
       open = line.text.indexOf(u"<!--"_s, open + 1)) {
    if (!isFree(line.taken, open, open + 1)) {
      continue;
    }
    const qsizetype close = line.text.indexOf(u"-->"_s, open + 4);
    const qsizetype end = close < 0 ? line.text.size() : close + 3;
    addFormat(open, end - open, colored(m_secondaryColor));
    line.taken.append({open, end});
    if (close < 0) {
      setCurrentBlockState(commentState);
      return;
    }
  }
}

// EDIT-08: two spaces or more end a line that is not blank.
void MarkdownHighlighter::highlightBreak(const QString &text) {
  qsizetype spaces = 0;
  while (spaces < text.size() && text.at(text.size() - 1 - spaces) == u' ') {
    ++spaces;
  }
  if (spaces >= 2 && spaces < text.size()) {
    QTextCharFormat mark;
    mark.setBackground(m_markColor);
    addFormat(text.size() - spaces, spaces, mark);
  }
}

void MarkdownHighlighter::addFormat(qsizetype start, qsizetype count,
                                    const QTextCharFormat &format) {
  const qsizetype end = start + count;
  qsizetype position = start;
  while (position < end) {
    const QTextCharFormat current = this->format(static_cast<int>(position));
    qsizetype next = position + 1;
    while (next < end && this->format(static_cast<int>(next)) == current) {
      ++next;
    }
    QTextCharFormat merged = current;
    merged.merge(format);
    setFormat(static_cast<int>(position), static_cast<int>(next - position),
              merged);
    position = next;
  }
}

QTextCharFormat MarkdownHighlighter::headingFormat(int level) const {
  constexpr std::array<qreal, 6> scales{1.5, 1.35, 1.2, 1.1, 1.0, 1.0};
  const qreal scale = scales.at(static_cast<std::size_t>(level - 1));
  QTextCharFormat format;
  format.setFontWeight(QFont::Bold);
  const QFont base = document()->defaultFont();
  if (base.pixelSize() > 0) {
    format.setProperty(QTextFormat::FontPixelSize,
                       qRound(base.pixelSize() * scale));
  } else {
    format.setFontPointSize(base.pointSizeF() * scale);
  }
  return format;
}

QTextCharFormat MarkdownHighlighter::colored(const QColor &color) {
  QTextCharFormat format;
  format.setForeground(color);
  return format;
}

QTextCharFormat MarkdownHighlighter::codeFormat() const {
  QTextCharFormat format;
  format.setBackground(m_codeColor);
  return format;
}

void MarkdownHighlighter::setColor(QColor &member, const QColor &color) {
  if (color == member) {
    return;
  }
  member = color;
  requestRehighlight();
  Q_EMIT colorsChanged();
}

void MarkdownHighlighter::requestRehighlight() {
  if (m_rehighlightPending) {
    return;
  }
  m_rehighlightPending = true;
  QMetaObject::invokeMethod(
      this,
      [this] {
        m_rehighlightPending = false;
        rehighlight();
      },
      Qt::QueuedConnection);
}

void MarkdownHighlighter::watch(QTextDocument *document) {
  if (document == m_watched) {
    return;
  }
  disconnect(m_watching);
  m_watched = document;
  m_frontmatter = {};
  if (m_watched) {
    m_watching = connect(m_watched, &QTextDocument::contentsChange, this,
                         [this](int position) { takeChange(position); });
  }
}

void MarkdownHighlighter::takeChange(int position) {
  const QTextDocument *document = this->document();
  if (document == nullptr) {
    return;
  }
  // Below the block, a change keeps it, unless line 0 opens a block that no
  // line closes.
  const bool unclosed = m_frontmatter.count == 0 && m_frontmatter.errorLine;
  const QTextBlock after =
      document->findBlockByNumber(std::max(m_frontmatter.count, 1));
  if (!unclosed && after.isValid() && position >= after.position()) {
    return;
  }
  findFrontmatter();
}

void MarkdownHighlighter::findFrontmatter() {
  QString lines;
  for (QTextBlock block = document()->begin(); block.isValid();
       block = block.next()) {
    lines += block.text();
    lines += u'\n';
    const bool fence = Frontmatter::isFence(block.text());
    if (block.blockNumber() == 0 ? !fence : fence) {
      break;
    }
  }
  const Frontmatter parsed = Frontmatter::parse(lines);
  const FrontmatterLines found{.count = parsed.lineCount(),
                               .errorLine = parsed.errorLine()};
  if (found == m_frontmatter) {
    return;
  }
  // The lines that change their colors.
  const int changed = std::max({m_frontmatter.count, found.count,
                                m_frontmatter.errorLine.value_or(-1) + 1,
                                found.errorLine.value_or(-1) + 1});
  m_frontmatter = found;
  QMetaObject::invokeMethod(
      this,
      [this, changed] {
        if (document() == nullptr) {
          return;
        }
        for (QTextBlock block = document()->begin();
             block.isValid() && block.blockNumber() < changed;
             block = block.next()) {
          rehighlightBlock(block);
        }
      },
      Qt::QueuedConnection);
}
