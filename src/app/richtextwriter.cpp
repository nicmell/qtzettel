#include "richtextwriter.h"

#include <QByteArray>

#include <algorithm>
#include <optional>
#include <ranges>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

QString escaped(QStringView text) { return text.toString().toHtmlEscaped(); }

QString anchorStart(const QString &href, const QString &style) {
  return u"<a href=\"%1\" style=\"%2\">"_s.arg(escaped(href), style);
}

// An anchor with no underline.
QString plainAnchorStart(const QString &href, const QColor &color) {
  return anchorStart(href,
                     u"color:%1;text-decoration:none"_s.arg(cssColorOf(color)));
}

bool isLoadableScheme(const QString &scheme) {
  return scheme == u"http" || scheme == u"https" || scheme == u"file" ||
         scheme == u"data";
}

// The text of a node with no children, or none for a node whose text is in its
// children.
std::optional<QString> ownTextOf(const InlineNode &node) {
  switch (node.type) {
  case InlineType::Text:
  case InlineType::Math:
  case InlineType::ColorSample:
    return node.text;
  case InlineType::Tag:
    return u'#' + node.text;
  case InlineType::Author:
    return u'@' + node.text;
  case InlineType::SoftBreak:
    return u" "_s;
  case InlineType::HardBreak:
    return u"\n"_s;
  case InlineType::FootnoteReference:
    return QString::number(node.number);
  case InlineType::Variable:
    return u"${"_s + node.text + u"}$"_s;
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
    return std::nullopt;
  }
  return std::nullopt;
}

} // namespace

QString cssColorOf(const QColor &color) {
  return u"rgba(%1,%2,%3,%4)"_s.arg(color.red())
      .arg(color.green())
      .arg(color.blue())
      .arg(color.alpha());
}

namespace {

QStringView nameOf(ViewerLink::Kind kind) {
  switch (kind) {
  case ViewerLink::Kind::Link:
    return u"link";
  case ViewerLink::Kind::Line:
    return u"line";
  case ViewerLink::Kind::Footnote:
    return u"footnote";
  case ViewerLink::Kind::Spoiler:
    return u"spoiler";
  case ViewerLink::Kind::Tag:
    return u"tag";
  case ViewerLink::Kind::Author:
    return u"author";
  }
  return {};
}

std::optional<ViewerLink::Kind> viewerLinkKindOf(QStringView name) {
  using enum ViewerLink::Kind;
  for (const ViewerLink::Kind kind :
       {Link, Line, Footnote, Spoiler, Tag, Author}) {
    if (nameOf(kind) == name) {
      return kind;
    }
  }
  return std::nullopt;
}

} // namespace

QString viewerHref(ViewerLink::Kind kind, const QString &value) {
  return u"qtzettel-"_s + nameOf(kind) + u':' +
         QString::fromLatin1(QUrl::toPercentEncoding(value));
}

std::optional<ViewerLink> viewerLinkOf(const QString &href) {
  constexpr QStringView prefix = u"qtzettel-";
  const qsizetype colon = href.indexOf(u':');
  if (!href.startsWith(prefix) || colon < 0) {
    return std::nullopt;
  }
  const std::optional<ViewerLink::Kind> kind = viewerLinkKindOf(
      QStringView(href).sliced(prefix.size(), colon - prefix.size()));
  if (!kind) {
    return std::nullopt;
  }
  return ViewerLink{
      .kind = *kind,
      .value = QUrl::fromPercentEncoding(href.sliced(colon + 1).toLatin1())};
}

QString plainAnchor(const QString &href, const QColor &color,
                    const QString &text) {
  return plainAnchorStart(href, color) + escaped(text) + u"</a>"_s;
}

QUrl imageUrlOf(const QString &source, const RichTextContext &context) {
  if (!hasUriScheme(source)) {
    return context.imageFiles.value(source);
  }
  const QUrl url(source);
  return isLoadableScheme(url.scheme()) ? url : QUrl();
}

QString plainTextOf(const QList<InlineNode> &nodes) {
  QString text;
  std::vector<const InlineNode *> pending;
  pending.reserve(static_cast<std::size_t>(nodes.size()));
  for (const InlineNode &node : std::views::reverse(nodes)) {
    pending.push_back(&node);
  }
  while (!pending.empty()) {
    const InlineNode *node = pending.back();
    pending.pop_back();
    if (const std::optional<QString> own = ownTextOf(*node)) {
      text += *own;
      continue;
    }
    for (const InlineNode &child : std::views::reverse(node->children)) {
      pending.push_back(&child);
    }
  }
  return text;
}

int spoilersIn(const QList<InlineNode> &nodes) {
  int count = 0;
  std::vector<const InlineNode *> pending;
  pending.reserve(static_cast<std::size_t>(nodes.size()));
  for (const InlineNode &node : nodes) {
    pending.push_back(&node);
  }
  while (!pending.empty()) {
    const InlineNode *node = pending.back();
    pending.pop_back();
    count += node->type == InlineType::Spoiler ? 1 : 0;
    for (const InlineNode &child : node->children) {
      pending.push_back(&child);
    }
  }
  return count;
}

RichTextWriter::RichTextWriter(const RichTextContext &context, int firstSpoiler)
    : m_context(&context), m_nextSpoiler(firstSpoiler) {}

void RichTextWriter::write(const QList<InlineNode> &nodes) {
  for (const InlineNode &node : std::views::reverse(nodes)) {
    m_steps.push_back({.node = &node, .close = {}, .endsAnchor = false});
  }
  while (!m_steps.empty()) {
    const Step step = std::move(m_steps.back());
    m_steps.pop_back();
    if (step.node != nullptr) {
      writeNode(*step.node);
      continue;
    }
    m_html += step.close;
    if (step.endsAnchor) {
      --m_anchors;
    }
  }
}

void RichTextWriter::setMatches(const QList<TextMatch> &matches) {
  m_matches = matches;
}

QString RichTextWriter::html() const { return m_html; }

QString RichTextWriter::plainText() const { return m_plain; }

int RichTextWriter::nextSpoiler() const { return m_nextSpoiler; }

void RichTextWriter::writeNode(const InlineNode &node) {
  switch (node.type) {
  case InlineType::Text:
    writeText(node.text);
    break;
  case InlineType::Strong:
    open(u"<b>"_s, node, u"</b>"_s);
    break;
  case InlineType::Emphasis:
    open(u"<i>"_s, node, u"</i>"_s);
    break;
  case InlineType::Underline:
    open(u"<u>"_s, node, u"</u>"_s);
    break;
  case InlineType::Strike:
    open(u"<s>"_s, node, u"</s>"_s);
    break;
  case InlineType::Superscript:
    open(u"<sup>"_s, node, u"</sup>"_s);
    break;
  case InlineType::Subscript:
    open(u"<sub>"_s, node, u"</sub>"_s);
    break;
  case InlineType::Mark:
    open(u"<span style=\"background-color:%1\">"_s.arg(
             cssColorOf(m_context->colors.mark)),
         node, u"</span>"_s);
    break;
  case InlineType::Spoiler:
    writeSpoiler(node);
    break;
  case InlineType::Code:
    writeCode(plainTextOf(node.children));
    break;
  // D6
  case InlineType::Math:
    writeCode(node.text);
    break;
  case InlineType::Link:
  case InlineType::WikiLink:
    writeLink(node);
    break;
  case InlineType::Image:
    writeImage(node);
    break;
  case InlineType::FootnoteReference:
    writeFootnoteReference(node);
    break;
  case InlineType::SoftBreak:
    writeText(u" ");
    break;
  case InlineType::HardBreak:
    m_html += u"<br/>"_s;
    m_plain += u'\n';
    break;
  case InlineType::Tag:
    writeAnchor(viewerHref(ViewerLink::Kind::Tag, node.text),
                m_context->colors.link, u'#' + node.text);
    break;
  case InlineType::Author:
    writeAnchor(viewerHref(ViewerLink::Kind::Author, node.text),
                m_context->colors.link, u'@' + node.text);
    break;
  case InlineType::Variable:
    writeVariable(node.text);
    break;
  case InlineType::ColorSample:
    writeColorSample(node.text);
    break;
  }
}

void RichTextWriter::open(const QString &html, const InlineNode &node,
                          const QString &close) {
  m_html += html;
  m_steps.push_back({.node = nullptr, .close = close, .endsAnchor = false});
  pushChildren(node);
}

void RichTextWriter::pushChildren(const InlineNode &node) {
  for (const InlineNode &child : std::views::reverse(node.children)) {
    m_steps.push_back({.node = &child, .close = {}, .endsAnchor = false});
  }
}

void RichTextWriter::writeText(QStringView text) {
  const qsizetype start = m_plain.size();
  m_plain += text;
  qsizetype done = 0;
  for (const TextMatch &match : std::as_const(m_matches)) {
    const qsizetype markStart = std::max(match.start - start, done);
    const qsizetype markEnd =
        std::min(match.start + match.length - start, text.size());
    if (markEnd <= markStart) {
      continue;
    }
    m_html += escaped(text.sliced(done, markStart - done));
    m_html += u"<span style=\"background-color:%1\">"_s.arg(
        cssColorOf(match.current ? m_context->colors.currentMatch
                                 : m_context->colors.match));
    m_html += escaped(text.sliced(markStart, markEnd - markStart));
    m_html += u"</span>"_s;
    done = markEnd;
  }
  m_html += escaped(text.sliced(done));
}

void RichTextWriter::writeCode(const QString &text) {
  m_html += u"<span style=\"font-family:'%1';background-color:%2\">"_s.arg(
      m_context->codeFamily, cssColorOf(m_context->colors.code));
  writeText(text);
  m_html += u"</span>"_s;
}

// LINK-10: a link with a URI scheme keeps its URL. Each other link holds its
// target as written, which the router resolves.
void RichTextWriter::writeLink(const InlineNode &node) {
  if (m_anchors > 0) {
    pushChildren(node);
    return;
  }
  const bool outside = hasUriScheme(node.target);
  const bool valid =
      outside ||
      m_context->links
              .resolve({.target = node.target, .notePath = m_context->notePath})
              .kind != LinkKind::Invalid;
  const QColor &color =
      valid ? m_context->colors.link : m_context->colors.invalidLink;
  const QString start = anchorStart(
      outside ? node.target : viewerHref(ViewerLink::Kind::Link, node.target),
      u"color:%1"_s.arg(cssColorOf(color)));
  if (node.children.isEmpty()) {
    m_html += start;
    writeText(node.target);
    m_html += u"</a>"_s;
    return;
  }
  m_html += start;
  ++m_anchors;
  m_steps.push_back({.node = nullptr, .close = u"</a>"_s, .endsAnchor = true});
  pushChildren(node);
}

void RichTextWriter::writeAnchor(const QString &href, const QColor &color,
                                 const QString &text) {
  if (m_anchors > 0) {
    writeText(text);
    return;
  }
  m_html += plainAnchorStart(href, color);
  writeText(text);
  m_html += u"</a>"_s;
}

// An image among other content is a link with its alt text, which opens the
// image.
void RichTextWriter::writeImage(const InlineNode &node) {
  m_nextSpoiler += spoilersIn(node.children);
  const QString alt = plainTextOf(node.children);
  const QString text = alt.isEmpty() ? node.target : alt;
  const QUrl url = imageUrlOf(node.target, *m_context);
  if (url.isEmpty()) {
    writeText(text);
    return;
  }
  writeAnchor(url.toString(QUrl::FullyEncoded), m_context->colors.link, text);
}

void RichTextWriter::writeFootnoteReference(const InlineNode &node) {
  m_html += u"<sup>"_s;
  writeAnchor(
      viewerHref(ViewerLink::Kind::Footnote, QString::number(node.number)),
      m_context->colors.link, QString::number(node.number));
  m_html += u"</sup>"_s;
}

// A hidden spoiler holds only its text, so that no mark gives it another
// color. Inside a link, it is no link of its own, so a tap follows the link.
void RichTextWriter::writeSpoiler(const InlineNode &node) {
  const int number = m_nextSpoiler++;
  if (m_context->shownSpoilers.contains(number)) {
    pushChildren(node);
    return;
  }
  const QString style =
      u"color:%1;background-color:%1;text-decoration:none"_s.arg(
          cssColorOf(m_context->colors.spoiler));
  const QString text = escaped(plainTextOf(node.children));
  if (m_anchors > 0) {
    m_html += u"<span style=\"%1\">%2</span>"_s.arg(style, text);
    return;
  }
  m_html += anchorStart(
      viewerHref(ViewerLink::Kind::Spoiler, QString::number(number)), style);
  m_html += text;
  m_html += u"</a>"_s;
}

void RichTextWriter::writeColorSample(const QString &color) {
  m_html += u"<span style=\"background-color:%1\">&nbsp;&nbsp;&nbsp;</span>"
            "&nbsp;"_s.arg(color.toHtmlEscaped());
  writeText(color);
}

// FM-05 to FM-07: a variable with no value shows as written.
void RichTextWriter::writeVariable(const QString &name) {
  writeText(variableValue(name, m_context->variables)
                .value_or(u"${"_s + name + u"}$"_s));
}
