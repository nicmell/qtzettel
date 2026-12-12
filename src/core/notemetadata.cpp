#include "notemetadata.h"

#include "filenames.h"
#include "frontmatter.h"
#include "markdowndocument.h"
#include "markdownparser.h"
#include "textkey.h"

#include <QChar>
#include <QSet>
#include <QStringTokenizer>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <optional>
#include <ranges>

using namespace Qt::StringLiterals;

namespace {

constexpr qsizetype previewWords = 50;
constexpr int wordsPerMinute = 200;
constexpr qsizetype minimumDateDigits = 6;
constexpr qsizetype maximumHeadingLevel = 6;
constexpr QStringView dateFormat = u"yyyyMMddHHmmss";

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

// The nodes of `nodes` and below them, each before its children.
QList<const InlineNode *> treeOf(const QList<InlineNode> &nodes) {
  QList<const InlineNode *> pending;
  pending.reserve(nodes.size());
  for (const InlineNode &node : std::views::reverse(nodes)) {
    pending.append(&node);
  }
  QList<const InlineNode *> tree;
  while (!pending.isEmpty()) {
    const InlineNode *node = pending.takeLast();
    tree.append(node);
    for (const InlineNode &child : std::views::reverse(node->children)) {
      pending.append(&child);
    }
  }
  return tree;
}

// The inline nodes of the blocks of `document` and of their table cells.
QList<const InlineNode *> nodesOf(const QList<const MarkdownBlock *> &blocks) {
  QList<const InlineNode *> nodes;
  for (const MarkdownBlock *block : blocks) {
    nodes.append(treeOf(block->inlines));
    for (const QList<TableCell> &row : block->rows) {
      for (const TableCell &cell : row) {
        nodes.append(treeOf(cell.inlines));
      }
    }
  }
  return nodes;
}

QString plainTextOf(const QList<InlineNode> &nodes) {
  QString text;
  const QList<const InlineNode *> tree = treeOf(nodes);
  for (const InlineNode *node : tree) {
    switch (node->type) {
    case InlineType::Text:
    case InlineType::Math:
    case InlineType::ColorSample:
      text += node->text;
      break;
    case InlineType::Tag:
      text += u'#' + node->text;
      break;
    case InlineType::Author:
      text += u'@' + node->text;
      break;
    case InlineType::Variable:
      text += u"${"_s + node->text + u"}$"_s;
      break;
    case InlineType::SoftBreak:
      text += u' ';
      break;
    case InlineType::HardBreak:
      text += u'\n';
      break;
    // The walk reads the content of these in their children. A footnote
    // reference has none.
    case InlineType::Strong:
    case InlineType::Emphasis:
    case InlineType::Underline:
    case InlineType::Strike:
    case InlineType::Superscript:
    case InlineType::Subscript:
    case InlineType::Mark:
    case InlineType::Spoiler:
    case InlineType::Code:
    case InlineType::Link:
    case InlineType::WikiLink:
    case InlineType::Image:
    case InlineType::FootnoteReference:
      break;
    }
  }
  return text;
}

// One line for each row, with a space between two cells.
QString plainTextOf(const QList<QList<TableCell>> &rows) {
  QString text;
  for (const QList<TableCell> &row : rows) {
    if (!text.isEmpty()) {
      text += u'\n';
    }
    for (qsizetype cell = 0; cell < row.size(); ++cell) {
      if (cell > 0) {
        text += u' ';
      }
      text += plainTextOf(row.at(cell).inlines);
    }
  }
  return text;
}

// The text of each block with a text, one block on each line.
QString bodyTextOf(const QList<const MarkdownBlock *> &blocks) {
  QStringList lines;
  for (const MarkdownBlock *block : blocks) {
    if (block->type == BlockType::CodeBlock ||
        block->type == BlockType::MathBlock) {
      lines.append(block->text);
    } else if (block->type == BlockType::Table) {
      lines.append(plainTextOf(block->rows));
    } else if (!block->inlines.isEmpty()) {
      lines.append(plainTextOf(block->inlines));
    }
  }
  return lines.join(u'\n');
}

// The end of each word of `text`: a segment of QTextBoundaryFinder::Word with a
// letter or a digit.
QList<qsizetype> wordEndsOf(const QString &text) {
  QList<qsizetype> ends;
  QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
  qsizetype start = 0;
  for (qsizetype end = finder.toNextBoundary(); end >= 0;
       end = finder.toNextBoundary()) {
    if (hasLetterOrNumber(QStringView(text).sliced(start, end - start))) {
      ends.append(end);
    }
    start = end;
  }
  return ends;
}

int graphemesOf(const QString &text) {
  QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
  int count = 0;
  while (finder.toNextBoundary() >= 0) {
    ++count;
  }
  return count;
}

// NAV-08: the first words of `text`, which has the word ends `wordEnds`. It
// leaves out the first line when that line is the title.
QString previewOf(const QString &text, const QList<qsizetype> &wordEnds,
                  const QString &title) {
  const qsizetype lineEnd = text.indexOf(u'\n');
  const qsizetype titleEnd = lineEnd < 0 ? text.size() : lineEnd;
  const qsizetype start =
      text.first(titleEnd).simplified() == title ? titleEnd : 0;
  const qsizetype skipped =
      std::ranges::upper_bound(wordEnds, start) - wordEnds.cbegin();
  if (wordEnds.size() - skipped <= previewWords) {
    return text.sliced(start).simplified();
  }
  const qsizetype end = wordEnds.at(skipped + previewWords - 1);
  return text.sliced(start, end - start).simplified() + u'\u2026';
}

QString slugOf(QStringView heading) {
  QString slug;
  slug.reserve(heading.size());
  const QList<uint> characters = heading.toString().toLower().toUcs4();
  for (const char32_t character : characters) {
    if (QChar::isLetterOrNumber(character) || QChar::isMark(character)) {
      slug += QChar::fromUcs4(character);
    } else {
      slug += u'-';
    }
  }
  return slug;
}

QList<NoteHeading> headingsIn(const QList<const MarkdownBlock *> &blocks) {
  QList<NoteHeading> headings;
  for (const MarkdownBlock *block : blocks) {
    if (block->type == BlockType::Heading) {
      const QString text = plainTextOf(block->inlines).simplified();
      headings.append({.level = block->level,
                       .text = text,
                       .slug = slugOf(text),
                       .line = block->firstLine});
    }
  }
  return headings;
}

// The one text of a scalar value.
std::optional<QString> scalarOf(const Frontmatter &frontmatter,
                                QStringView key) {
  const std::optional<FrontmatterValue> value = frontmatter.value(key);
  if (!value || value->kind != FrontmatterValue::Kind::Scalar) {
    return std::nullopt;
  }
  return value->texts.value(0).trimmed();
}

bool isTrue(const Frontmatter &frontmatter, QStringView key) {
  return scalarOf(frontmatter, key).value_or(QString()) == u"true";
}

// The items of a list value, or the text of a scalar.
QStringList textsOf(const Frontmatter &frontmatter, QStringView key) {
  const std::optional<FrontmatterValue> value = frontmatter.value(key);
  if (!value || value->kind == FrontmatterValue::Kind::Raw) {
    return {};
  }
  return value->texts;
}

// TAG-03: a scalar splits at its commas, and a list item is one tag.
QStringList tagTextsOf(const Frontmatter &frontmatter, QStringView key) {
  const std::optional<FrontmatterValue> value = frontmatter.value(key);
  if (!value || value->kind != FrontmatterValue::Kind::Scalar) {
    return textsOf(frontmatter, key);
  }
  QStringList tags = value->texts.value(0).split(u',');
  for (QString &tag : tags) {
    tag = tag.trimmed();
  }
  return tags;
}

// The names of `texts`, each key once, with the first form of each.
QList<NoteName> namesOf(const QStringList &texts) {
  QList<NoteName> names;
  names.reserve(texts.size());
  QSet<QString> keys;
  for (const QString &text : texts) {
    const QString display = text.trimmed();
    QString key = comparisonKey(display);
    if (!display.isEmpty() && !keys.contains(key)) {
      keys.insert(key);
      names.append({.display = display, .key = std::move(key)});
    }
  }
  return names;
}

QStringList textsOfType(const QList<const InlineNode *> &nodes,
                        InlineType type) {
  QStringList texts;
  for (const InlineNode *node : nodes) {
    if (node->type == type) {
      texts.append(node->text);
    }
  }
  return texts;
}

QList<NoteName> tagsOf(const Frontmatter &frontmatter,
                       const QList<const InlineNode *> &nodes,
                       const RepositoryConfig &config) {
  QStringList texts = tagTextsOf(frontmatter, u"tags");
  texts.append(tagTextsOf(frontmatter, u"tag"));
  texts.append(tagTextsOf(frontmatter, u"keywords"));
  texts.append(textsOfType(nodes, InlineType::Tag));
  texts.removeIf(
      [&config](const QString &tag) { return config.isExcludedTag(tag); });
  return namesOf(texts);
}

QList<NoteName> authorsOf(const Frontmatter &frontmatter,
                          const QList<const InlineNode *> &nodes) {
  QStringList texts = textsOf(frontmatter, u"author");
  texts.append(textsOf(frontmatter, u"authors"));
  texts.append(textsOfType(nodes, InlineType::Author));
  return namesOf(texts);
}

QList<NoteAttribute> attributesOf(const Frontmatter &frontmatter) {
  QList<NoteAttribute> attributes;
  for (const FrontmatterEntry &entry : frontmatter.entries()) {
    if (entry.value.kind != FrontmatterValue::Kind::Raw) {
      attributes.append({.key = entry.key, .values = entry.value.texts});
    }
  }
  return attributes;
}

QStringList linksOf(const QList<const InlineNode *> &nodes) {
  QStringList links;
  for (const InlineNode *node : nodes) {
    if ((node->type == InlineType::WikiLink ||
         node->type == InlineType::Link) &&
        !node->target.isEmpty() && !hasUriScheme(node->target)) {
      links.append(node->target);
    }
  }
  links.removeDuplicates();
  return links;
}

QStringList imagesOf(const QList<const InlineNode *> &nodes) {
  QStringList images;
  for (const InlineNode *node : nodes) {
    if (node->type == InlineType::Image && !node->target.isEmpty()) {
      images.append(node->target);
    }
  }
  images.removeDuplicates();
  return images;
}

QString noteIdOf(const Frontmatter &frontmatter, const RepositoryConfig &config,
                 const QString &fileName) {
  for (const QStringView key : {u"id", u"uid"}) {
    const QString value = scalarOf(frontmatter, key).value_or(QString());
    if (!value.isEmpty() &&
        (config.uidRegex().isEmpty() || config.noteId(value) == value)) {
      return value;
    }
  }
  return config.noteId(fileName);
}

// Q-04: an even count of digits, at most 14, is a prefix of yyyyMMddHHmmss.
std::optional<QDateTime> dateOfDigits(QStringView digits) {
  qsizetype count = std::min(digits.size(), dateFormat.size());
  count -= count % 2;
  if (count < minimumDateDigits) {
    return std::nullopt;
  }
  QDateTime date = QDateTime::fromString(digits.first(count).toString(),
                                         dateFormat.first(count).toString());
  if (!date.isValid()) {
    return std::nullopt;
  }
  return date;
}

bool isDigits(QStringView text) {
  return !text.isEmpty() && std::ranges::all_of(text, [](QChar character) {
    return character >= u'0' && character <= u'9';
  });
}

// NOTE-13, NOTE-14 and Q-03.
QDateTime createdOf(const Frontmatter &frontmatter, const NoteSource &note) {
  const QString date = scalarOf(frontmatter, u"date").value_or(QString());
  if (isDigits(date)) {
    if (const std::optional<QDateTime> created = dateOfDigits(date)) {
      return *created;
    }
  }
  const QStringView name = note.fileName;
  const auto *const digitsEnd =
      std::ranges::find_if_not(name, [](QChar character) {
        return character >= u'0' && character <= u'9';
      });
  const qsizetype digits = std::distance(name.begin(), digitsEnd);
  return dateOfDigits(name.first(digits)).value_or(note.modified);
}

// `line` without the marker of an ATX heading.
QStringView withoutHeadingMarker(QStringView line) {
  const qsizetype hashes = std::distance(
      line.begin(), std::ranges::find_if_not(line, [](QChar character) {
        return character == u'#';
      }));
  if (hashes == 0 || hashes > maximumHeadingLevel ||
      (hashes < line.size() && !line.at(hashes).isSpace())) {
    return line;
  }
  return line.sliced(hashes).trimmed();
}

// REPO-09: the first line of the body that is not empty.
QString firstLineOf(QStringView text, int bodyLine) {
  int number = 0;
  for (const QStringView line : qTokenize(text, u'\n')) {
    const QStringView trimmed = line.trimmed();
    if (number >= bodyLine && !trimmed.isEmpty()) {
      return withoutHeadingMarker(trimmed).toString();
    }
    ++number;
  }
  return {};
}

// REPO-08: the frontmatter title, else the first heading, else the file name.
QString titleOf(const NoteSource &note, const MarkdownDocument &document,
                const QList<NoteHeading> &headings, TitleSource source) {
  const QString frontmatter =
      scalarOf(document.frontmatter, u"title").value_or(QString());
  const QString heading =
      headings.isEmpty() ? QString() : headings.first().text;
  QString title;
  switch (source) {
  case TitleSource::Default:
    title = frontmatter.isEmpty() ? heading : frontmatter;
    break;
  case TitleSource::Frontmatter:
    title = frontmatter;
    break;
  case TitleSource::FirstHeading:
    title = heading;
    break;
  case TitleSource::FirstLine:
    title = firstLineOf(note.text, document.frontmatter.lineCount());
    break;
  case TitleSource::FileName:
    break;
  }
  return title.isEmpty() ? FileNames::stemOf(note.fileName).toString() : title;
}

} // namespace

NoteMetadata readMetadata(const NoteSource &note,
                          const RepositoryConfig &config,
                          TitleSource titleSource) {
  const MarkdownDocument document = MarkdownParser::parse(note.text);
  const Frontmatter &frontmatter = document.frontmatter;
  const QList<const MarkdownBlock *> blocks = blocksOf(document);
  const QList<const InlineNode *> nodes = nodesOf(blocks);
  NoteMetadata metadata;
  metadata.headings = headingsIn(blocks);
  metadata.title = titleOf(note, document, metadata.headings, titleSource);
  metadata.noteId = noteIdOf(frontmatter, config, note.fileName);
  metadata.created = createdOf(frontmatter, note);
  metadata.tags = tagsOf(frontmatter, nodes, config);
  metadata.authors = authorsOf(frontmatter, nodes);
  metadata.attributes = attributesOf(frontmatter);
  metadata.pinned = isTrue(frontmatter, u"pin");
  metadata.bookmarked =
      isTrue(frontmatter, u"bookmark") || isTrue(frontmatter, u"star");
  metadata.links = linksOf(nodes);
  metadata.images = imagesOf(nodes);
  metadata.plainText = bodyTextOf(blocks);
  const QList<qsizetype> wordEnds = wordEndsOf(metadata.plainText);
  metadata.words = static_cast<int>(wordEnds.size());
  metadata.characters = graphemesOf(metadata.plainText);
  metadata.readingMinutes =
      (metadata.words + wordsPerMinute - 1) / wordsPerMinute;
  metadata.preview = previewOf(metadata.plainText, wordEnds, metadata.title);
  return metadata;
}

QList<NoteHeading> headingsOf(const MarkdownDocument &document) {
  return headingsIn(blocksOf(document));
}

bool hasUriScheme(QStringView target) {
  const auto isAsciiLetter = [](QChar character) {
    return (character >= u'a' && character <= u'z') ||
           (character >= u'A' && character <= u'Z');
  };
  if (target.isEmpty() || !isAsciiLetter(target.front())) {
    return false;
  }
  // RFC 3986: a letter, then letters, digits, +, - and ., then a colon.
  for (const QChar character : target.sliced(1)) {
    if (character == u':') {
      return true;
    }
    const bool schemeCharacter =
        isAsciiLetter(character) || (character >= u'0' && character <= u'9') ||
        character == u'+' || character == u'-' || character == u'.';
    if (!schemeCharacter) {
      return false;
    }
  }
  return false;
}
