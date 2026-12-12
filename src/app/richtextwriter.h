#pragma once

#include "linkresolver.h"
#include "markdowndocument.h"

#include <QColor>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringView>
#include <QUrl>

#include <vector>

// The colors that the rich text of the viewer writes. Each link takes one,
// because a Text item does not color the links of rich text.
struct RichTextColors {
  QColor link;
  QColor invalidLink;
  QColor mark;
  QColor code;
  QColor spoiler;
};

// What the rich text of the nodes of a note needs from the note.
struct RichTextContext {
  QString notePath;
  LinkResolver links{QList<LinkableNote>()};
  // Each image source with no URI scheme, and the URL of its file, or an
  // empty URL for a missing file.
  QHash<QString, QUrl> imageFiles;
  // The spoilers that the user showed, by their number in the note.
  QSet<int> shownSpoilers;
  QString codeFamily;
  RichTextColors colors;
};

// A color of CSS, with its alpha.
QString cssColorOf(const QColor &color);

// A link of the viewer, such as `qtzettel-tag:travel`, with `value`
// percent-encoded.
QString viewerHref(QStringView kind, const QString &value);

// An `a` tag with no underline, around `text`, which it escapes.
QString plainAnchor(const QString &href, const QColor &color,
                    const QString &text);

// The URL that loads the image `source` of a note, or an empty URL. D8: a map
// source such as `latlong:` has none.
QUrl imageUrlOf(const QString &source, const RichTextContext &context);

// The text of `nodes` with no marks.
QString plainTextOf(const QList<InlineNode> &nodes);

// Writes inline nodes as the rich text of a Text item, with each character of
// the note escaped. The tags are those of the rich text subset of Qt.
class RichTextWriter {
public:
  // `firstSpoiler` is the number of the first spoiler that the writer meets.
  RichTextWriter(const RichTextContext &context, int firstSpoiler);

  void write(const QList<InlineNode> &nodes);
  [[nodiscard]] QString html() const;
  // The number of the next spoiler after the nodes that the writer wrote.
  [[nodiscard]] int nextSpoiler() const;

private:
  // A step of the walk of the nodes: a node to write, or else the HTML that
  // closes a node after its children.
  struct Step {
    const InlineNode *node = nullptr;
    QString close;
    // The HTML closes an anchor.
    bool endsAnchor = false;
  };

  void writeNode(const InlineNode &node);
  // Writes `html`, then the children of `node`, then `close`.
  void open(const QString &html, const InlineNode &node, const QString &close);
  void pushChildren(const InlineNode &node);
  void writeText(QStringView text);
  void writeCode(const QString &text);
  void writeLink(const InlineNode &node);
  void writeAnchor(const QString &href, const QColor &color,
                   const QString &text);
  void writeImage(const InlineNode &node);
  void writeFootnoteReference(const InlineNode &node);
  void writeSpoiler(const InlineNode &node);
  void writeColorSample(const QString &color);
  void writeVariable(const QString &name);

  const RichTextContext *m_context;
  QString m_html;
  int m_nextSpoiler;
  // The depth of the anchors around the next node. An anchor never holds
  // another one.
  int m_anchors = 0;
  std::vector<Step> m_steps;
};
