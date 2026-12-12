#pragma once

#include "frontmatter.h"

#include <QList>
#include <QString>
#include <Qt>

enum class InlineType {
  Text,
  Strong,
  Emphasis,
  Underline,
  Strike,
  Superscript,
  Subscript,
  Mark,
  Spoiler,
  Code,
  Link,
  WikiLink,
  Image,
  FootnoteReference,
  SoftBreak,
  HardBreak,
  Tag,
  Author,
  Variable,
  ColorSample,
  Math,
};

// A piece of the content of a block. A mark, a link and an image hold their
// content in `children`.
struct InlineNode {
  InlineType type = InlineType::Text;
  // Text and Math: the text. Tag and Author: the name, with no # or @.
  // Variable: the text between `${` and `}$`. ColorSample: the color, such as
  // #3A7BD5.
  QString text;
  // As written. Link: the href. WikiLink: the target. Image: the source.
  // FootnoteReference: the label.
  QString target;
  // Image: the width that an img tag sets, or 0.
  int width = 0;
  // FootnoteReference: the number of the footnote.
  int number = 0;
  QList<InlineNode> children;
};

enum class BlockType {
  Heading,
  Paragraph,
  Quote,
  CodeBlock,
  MathBlock,
  List,
  ListItem,
  Table,
  Rule,
  FootnoteDefinition,
  // A paragraph of `[TOC]` alone.
  Contents,
};

enum class TaskState {
  None,
  Open,
  Done,
};

struct TableCell {
  QList<InlineNode> inlines;
  Qt::Alignment alignment = Qt::AlignLeft;
};

struct MarkdownBlock {
  BlockType type = BlockType::Paragraph;
  // The 0-based lines of the source of the block, in the whole note.
  int firstLine = 0;
  int lastLine = 0;
  // Heading: 1 to 6.
  int level = 0;
  // List: a numbered list, and its first number.
  bool ordered = false;
  int start = 0;
  // ListItem.
  TaskState task = TaskState::None;
  // CodeBlock: the first word after the fence.
  QString language;
  // CodeBlock and MathBlock: the content, with no line break at its end.
  QString text;
  // FootnoteDefinition: the number of the footnote, and its label.
  int number = 0;
  QString label;
  // Heading and Paragraph.
  QList<InlineNode> inlines;
  // Quote, List, ListItem and FootnoteDefinition.
  QList<MarkdownBlock> children;
  // Table: the rows of cells, with the header row first.
  QList<QList<TableCell>> rows;
};

// The blocks of a note. The definitions of the footnotes come last, in the
// order of their first references.
struct MarkdownDocument {
  Frontmatter frontmatter;
  QList<MarkdownBlock> blocks;
};
