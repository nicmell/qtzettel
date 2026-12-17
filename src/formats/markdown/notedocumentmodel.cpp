#include "notedocumentmodel.h"

#include "codefont.h"
#include "fileoperations.h"
#include "linkresolver.h"
#include "markdownparser.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMetaObject>

#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

// The indent of each level of the contents, in pixels.
constexpr int contentsIndent = 20;
constexpr std::array bullets{u'•', u'◦', u'▪'};

// A paragraph that holds images and nothing else but space.
bool holdsOnlyImages(const QList<InlineNode> &nodes) {
  bool image = false;
  for (const InlineNode &node : nodes) {
    if (node.type == InlineType::Image) {
      image = true;
    } else if (node.type != InlineType::SoftBreak &&
               node.type != InlineType::HardBreak &&
               (node.type != InlineType::Text ||
                !node.text.trimmed().isEmpty())) {
      return false;
    }
  }
  return image;
}

InlineNode codeNodeOf(const QString &text) {
  InlineNode code;
  code.type = InlineType::Code;
  InlineNode content;
  content.text = text;
  code.children.append(std::move(content));
  return code;
}

// The inline content of `root` and of the blocks inside it, in their order.
void appendTextsOf(const MarkdownBlock &root, QList<QList<InlineNode>> &texts) {
  std::vector<const MarkdownBlock *> pending{&root};
  while (!pending.empty()) {
    const MarkdownBlock *block = pending.back();
    pending.pop_back();
    if (!block->inlines.isEmpty()) {
      texts.append(block->inlines);
    }
    if (block->type == BlockType::CodeBlock ||
        block->type == BlockType::MathBlock) {
      texts.append({codeNodeOf(block->text)});
    }
    for (const MarkdownBlock &child : std::views::reverse(block->children)) {
      pending.push_back(&child);
    }
  }
}

NoteDocumentModel::Task taskOf(TaskState state) {
  switch (state) {
  case TaskState::None:
    return NoteDocumentModel::Task::None;
  case TaskState::Open:
    return NoteDocumentModel::Task::Open;
  case TaskState::Done:
    return NoteDocumentModel::Task::Done;
  }
  return NoteDocumentModel::Task::None;
}

QString preHtml(const QString &code, const QString &family) {
  return u"<pre style=\"margin-top:0;margin-bottom:0;font-family:'%1'\">%2"
         "</pre>"_s.arg(family, code);
}

// VIEW-07: the matches of `find` in `text`, in any letter case. The match
// `current` of them is the current one.
QList<TextMatch> matchesIn(const QString &text, const QString &find,
                           int current) {
  QList<TextMatch> matches;
  qsizetype found = text.indexOf(find, 0, Qt::CaseInsensitive);
  while (found >= 0) {
    matches.append({.start = found,
                    .length = find.size(),
                    .current = matches.size() == current});
    found = text.indexOf(find, found + find.size(), Qt::CaseInsensitive);
  }
  return matches;
}

// The text of the spoiler `number` of `texts`, counted from 0 in the order
// of the writer.
QString spoilerTextOf(const QList<QList<InlineNode>> &texts, int number) {
  int spoiler = 0;
  for (const QList<InlineNode> &nodes : texts) {
    std::vector<const InlineNode *> pending;
    pending.reserve(static_cast<std::size_t>(nodes.size()));
    for (const InlineNode &node : std::views::reverse(nodes)) {
      pending.push_back(&node);
    }
    while (!pending.empty()) {
      const InlineNode *node = pending.back();
      pending.pop_back();
      if (node->type == InlineType::Spoiler && spoiler++ == number) {
        return plainTextOf(node->children);
      }
      for (const InlineNode &child : std::views::reverse(node->children)) {
        pending.push_back(&child);
      }
    }
  }
  return {};
}

void copyText(const QString &text) {
  QGuiApplication::clipboard()->setText(text);
}

} // namespace

// Flattens the blocks of a note into the rows of the view.
class NoteDocumentModel::RowBuilder {
public:
  // The footnotes come after a rule.
  void addAll(const QList<MarkdownBlock> &blocks) {
    bool footnotes = false;
    for (const MarkdownBlock &block : blocks) {
      if (block.type == BlockType::FootnoteDefinition && !footnotes) {
        footnotes = true;
        append(Kind::Rule, block, {});
      }
      addTree(block);
    }
  }

  [[nodiscard]] std::vector<Row> takeRows() {
    return std::exchange(m_rows, {});
  }

private:
  struct Depths {
    int list = 0;
    int quote = 0;
  };

  // The first row of a list item takes the marker or the task of the item.
  struct ItemStart {
    QString marker;
    Task task = Task::None;
    int taskLine = -1;
  };

  // A step of the walk of the blocks: a block to add, or the start or the end
  // of a list item.
  struct Step {
    enum class Action { Add, StartItem, EndItem };

    Action action = Action::Add;
    const MarkdownBlock *block = nullptr;
    Depths depths;
    // StartItem: the bullet or the number of the item.
    QString marker;
  };

  void addTree(const MarkdownBlock &root) {
    m_steps.push_back({.action = Step::Action::Add,
                       .block = &root,
                       .depths = {},
                       .marker = {}});
    while (!m_steps.empty()) {
      const Step step = std::move(m_steps.back());
      m_steps.pop_back();
      take(step);
    }
  }

  void take(const Step &step) {
    switch (step.action) {
    case Step::Action::Add:
      add(*step.block, step.depths);
      break;
    case Step::Action::StartItem:
      m_itemStart = ItemStart{.marker = step.marker,
                              .task = taskOf(step.block->task),
                              .taskLine = step.block->firstLine};
      break;
    // An empty item gives an empty row for its marker.
    case Step::Action::EndItem:
      if (m_itemStart) {
        append(Kind::Text, *step.block, step.depths).texts = {{}};
      }
      break;
    }
  }

  Row &append(Kind kind, const MarkdownBlock &block, Depths depths) {
    Row row;
    row.kind = kind;
    row.line = block.firstLine;
    row.listDepth = depths.list;
    row.quoteDepth = depths.quote;
    if (m_itemStart) {
      row.task = m_itemStart->task;
      row.marker = row.task == Task::None ? m_itemStart->marker : QString();
      row.taskLine = m_itemStart->taskLine;
      m_itemStart.reset();
    }
    return m_rows.emplace_back(std::move(row));
  }

  void add(const MarkdownBlock &block, Depths depths) {
    switch (block.type) {
    case BlockType::Heading:
      addText(Kind::Heading, block, depths);
      break;
    case BlockType::Paragraph:
      addParagraph(block, depths);
      break;
    case BlockType::Quote:
      pushChildren(block, {.list = depths.list, .quote = depths.quote + 1});
      break;
    case BlockType::List:
      pushList(block, depths);
      break;
    case BlockType::ListItem:
      pushItem(block, {}, depths);
      break;
    case BlockType::CodeBlock:
      addCode(Kind::Code, block, depths);
      break;
    case BlockType::MathBlock:
      addCode(Kind::Math, block, depths);
      break;
    case BlockType::Table:
      addTable(block, depths);
      break;
    case BlockType::Rule:
      append(Kind::Rule, block, depths);
      break;
    case BlockType::FootnoteDefinition:
      addFootnote(block);
      break;
    case BlockType::Contents:
      append(Kind::Contents, block, depths);
      break;
    }
  }

  // The source is the one text of the row, so that the search finds it.
  void addCode(Kind kind, const MarkdownBlock &block, Depths depths) {
    Row &row = append(kind, block, depths);
    row.code = block.text;
    InlineNode text;
    text.text = block.text;
    row.texts = {{text}};
  }

  void addText(Kind kind, const MarkdownBlock &block, Depths depths) {
    Row &row = append(kind, block, depths);
    row.level = block.level;
    row.texts = {block.inlines};
    countSpoilers(row);
  }

  // A paragraph of images gives a row for each image. The first paragraph of
  // a task stays one text row, which has the checkbox.
  void addParagraph(const MarkdownBlock &block, Depths depths) {
    const bool task = m_itemStart && m_itemStart->task != Task::None;
    if (task || !holdsOnlyImages(block.inlines)) {
      addText(Kind::Text, block, depths);
      return;
    }
    for (const InlineNode &node : block.inlines) {
      if (node.type != InlineType::Image) {
        continue;
      }
      Row &row = append(Kind::Image, block, depths);
      row.imageSource = node.target;
      const QString alt = plainTextOf(node.children);
      row.alt = alt.isEmpty() ? node.target : alt;
      row.imageWidth = std::max(node.width, 0);
    }
  }

  // The last child goes on the stack first, so that the first one comes out
  // first.
  void pushChildren(const MarkdownBlock &block, Depths depths) {
    for (const MarkdownBlock &child : std::views::reverse(block.children)) {
      m_steps.push_back({.action = Step::Action::Add,
                         .block = &child,
                         .depths = depths,
                         .marker = {}});
    }
  }

  void pushList(const MarkdownBlock &list, Depths depths) {
    const Depths inner{.list = depths.list + 1, .quote = depths.quote};
    const QString bullet(
        bullets.at(static_cast<std::size_t>(depths.list) % bullets.size()));
    for (qsizetype item = list.children.size() - 1; item >= 0; --item) {
      pushItem(list.children.at(item),
               list.ordered ? u"%1."_s.arg(list.start + item) : bullet, inner);
    }
  }

  void pushItem(const MarkdownBlock &item, const QString &marker,
                Depths depths) {
    m_steps.push_back({.action = Step::Action::EndItem,
                       .block = &item,
                       .depths = depths,
                       .marker = {}});
    pushChildren(item, depths);
    m_steps.push_back({.action = Step::Action::StartItem,
                       .block = &item,
                       .depths = depths,
                       .marker = marker});
  }

  void addTable(const MarkdownBlock &table, Depths depths) {
    Row &row = append(Kind::Table, table, depths);
    for (const QList<TableCell> &cells : table.rows) {
      row.columns = std::max(row.columns, static_cast<int>(cells.size()));
    }
    for (const QList<TableCell> &cells : table.rows) {
      for (int column = 0; column < row.columns; ++column) {
        row.texts.append(cells.value(column).inlines);
      }
    }
    const QList<TableCell> header = table.rows.value(0);
    for (int column = 0; column < row.columns; ++column) {
      row.alignments.append(static_cast<int>(
          header
              .value(column,
                     TableCell{.inlines = {}, .alignment = Qt::AlignLeft})
              .alignment));
    }
    countSpoilers(row);
  }

  void addFootnote(const MarkdownBlock &footnote) {
    Row &row = append(Kind::Footnote, footnote, {});
    row.footnote = footnote.number;
    row.marker = u"%1."_s.arg(footnote.number);
    appendTextsOf(footnote, row.texts);
    countSpoilers(row);
  }

  void countSpoilers(Row &row) {
    row.firstSpoiler = m_spoilers;
    for (const QList<InlineNode> &nodes : std::as_const(row.texts)) {
      row.spoilers += spoilersIn(nodes);
    }
    m_spoilers += row.spoilers;
  }

  std::vector<Row> m_rows;
  std::vector<Step> m_steps;
  std::optional<ItemStart> m_itemStart;
  int m_spoilers = 0;
};

NoteDocumentModel::NoteDocumentModel(QObject *parent)
    : QAbstractListModel(parent) {
  m_context.codeFamily = ::codeFont().family();
}

NoteSession *NoteDocumentModel::session() const { return m_session; }

void NoteDocumentModel::setSession(NoteSession *session) {
  if (session == m_session) {
    return;
  }
  if (m_session) {
    disconnect(m_session, nullptr, this, nullptr);
  }
  m_session = session;
  if (m_session) {
    connect(m_session, &NoteSession::noteChanged, this,
            &NoteDocumentModel::rebuild);
  }
  Q_EMIT sessionChanged();
  rebuild();
}

AppConfiguration *NoteDocumentModel::configuration() const {
  return m_configuration;
}

void NoteDocumentModel::setConfiguration(AppConfiguration *configuration) {
  if (configuration == m_configuration) {
    return;
  }
  if (m_configuration) {
    disconnect(m_configuration, nullptr, this, nullptr);
  }
  m_configuration = configuration;
  if (m_configuration) {
    connect(m_configuration, &AppConfiguration::inlineMathChanged, this,
            &NoteDocumentModel::rebuild);
  }
  Q_EMIT configurationChanged();
  rebuild();
}

bool NoteDocumentModel::shown() const { return m_shown; }

void NoteDocumentModel::setShown(bool shown) {
  if (shown == m_shown) {
    return;
  }
  m_shown = shown;
  Q_EMIT shownChanged();
  if (m_shown && m_stale) {
    rebuild();
  }
}

QColor NoteDocumentModel::linkColor() const { return m_context.colors.link; }

void NoteDocumentModel::setLinkColor(const QColor &color) {
  setColor(&RichTextColors::link, color);
}

QColor NoteDocumentModel::invalidLinkColor() const {
  return m_context.colors.invalidLink;
}

void NoteDocumentModel::setInvalidLinkColor(const QColor &color) {
  setColor(&RichTextColors::invalidLink, color);
}

QColor NoteDocumentModel::markColor() const { return m_context.colors.mark; }

void NoteDocumentModel::setMarkColor(const QColor &color) {
  setColor(&RichTextColors::mark, color);
}

QColor NoteDocumentModel::codeColor() const { return m_context.colors.code; }

void NoteDocumentModel::setCodeColor(const QColor &color) {
  setColor(&RichTextColors::code, color);
}

QColor NoteDocumentModel::spoilerColor() const {
  return m_context.colors.spoiler;
}

void NoteDocumentModel::setSpoilerColor(const QColor &color) {
  setColor(&RichTextColors::spoiler, color);
}

QColor NoteDocumentModel::matchColor() const { return m_context.colors.match; }

void NoteDocumentModel::setMatchColor(const QColor &color) {
  setColor(&RichTextColors::match, color);
}

QColor NoteDocumentModel::currentMatchColor() const {
  return m_context.colors.currentMatch;
}

void NoteDocumentModel::setCurrentMatchColor(const QColor &color) {
  setColor(&RichTextColors::currentMatch, color);
}

QFont NoteDocumentModel::codeFont() { return ::codeFont(); }

QString NoteDocumentModel::findText() const { return m_findText; }

void NoteDocumentModel::setFindText(const QString &text) {
  if (text == m_findText) {
    return;
  }
  m_findText = text;
  m_currentMatch = text.isEmpty() ? -1 : 0;
  renderRows();
  if (m_matchCount == 0) {
    m_currentMatch = -1;
  }
  if (!m_rows.empty()) {
    Q_EMIT dataChanged(index(0), index(rowCount() - 1), {TextRole, CellsRole});
  }
  Q_EMIT findChanged();
}

int NoteDocumentModel::matchCount() const { return m_matchCount; }

int NoteDocumentModel::currentMatch() const { return m_currentMatch; }

int NoteDocumentModel::currentMatchRow() const {
  return rowOf(m_currentMatch, &Row::firstMatch, &Row::matches);
}

void NoteDocumentModel::findNext() { moveCurrentMatch(1); }

void NoteDocumentModel::findPrevious() { moveCurrentMatch(-1); }

void NoteDocumentModel::toggleTask(int row) {
  if (m_session && row >= 0 && row < rowCount() &&
      rowAt(row).task != Task::None) {
    m_session->toggleTask(rowAt(row).taskLine);
  }
}

void NoteDocumentModel::showSpoiler(int spoiler) {
  m_context.shownSpoilers.insert(spoiler);
  // The text of the spoiler can hold matches of the search.
  if (!m_findText.isEmpty()) {
    renderRows();
    settleCurrentMatch();
    Q_EMIT dataChanged(index(0), index(rowCount() - 1), {TextRole, CellsRole});
    Q_EMIT findChanged();
    return;
  }
  renderRow(rowOf(spoiler, &Row::firstSpoiler, &Row::spoilers));
}

void NoteDocumentModel::copySpoiler(int spoiler) const {
  const int row = rowOf(spoiler, &Row::firstSpoiler, &Row::spoilers);
  if (row >= 0) {
    copyText(
        spoilerTextOf(rowAt(row).texts, spoiler - rowAt(row).firstSpoiler));
  }
}

void NoteDocumentModel::copyCode(int row) const {
  if (row >= 0 && row < rowCount()) {
    copyText(rowAt(row).code);
  }
}

int NoteDocumentModel::rowForHeading(const QString &reference) const {
  const std::optional<NoteHeading> heading = findHeading(m_headings, reference);
  return heading ? rowForLine(heading->line) : -1;
}

int NoteDocumentModel::rowForFootnote(int number) const {
  const auto found = std::ranges::find_if(m_rows, [number](const Row &row) {
    return row.kind == Kind::Footnote && row.footnote == number;
  });
  return found == m_rows.cend()
             ? -1
             : static_cast<int>(std::distance(m_rows.cbegin(), found));
}

int NoteDocumentModel::rowForLine(int line) const {
  const auto exact = std::ranges::find(m_rows, line, &Row::line);
  if (exact != m_rows.cend()) {
    return static_cast<int>(std::distance(m_rows.cbegin(), exact));
  }
  // The footnotes come last, whatever their lines.
  int found = m_rows.empty() ? -1 : 0;
  for (int row = 0; row < rowCount(); ++row) {
    if (rowAt(row).kind != Kind::Footnote && rowAt(row).line <= line) {
      found = row;
    }
  }
  return found;
}

int NoteDocumentModel::lineAt(int row) const {
  return row >= 0 && row < rowCount() ? rowAt(row).line : -1;
}

int NoteDocumentModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant NoteDocumentModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const Row &row = rowAt(index.row());
  switch (role) {
  case KindRole:
    return QVariant::fromValue(row.kind);
  case Qt::DisplayRole:
  case TextRole:
    return row.html;
  case LineRole:
    return row.line;
  case LevelRole:
    return row.level;
  case ListDepthRole:
    return row.listDepth;
  case QuoteDepthRole:
    return row.quoteDepth;
  case MarkerRole:
    return row.marker;
  case TaskRole:
    return QVariant::fromValue(row.task);
  case CodeRole:
    return row.code;
  case CellsRole:
    return row.cells;
  case ColumnsRole:
    return row.columns;
  case AlignmentsRole:
    return QVariant::fromValue(row.alignments);
  case SourceRole:
    return imageUrlOf(row.imageSource, m_context);
  case AltRole:
    return row.alt;
  case ImageWidthRole:
    return row.imageWidth;
  default:
    return {};
  }
}

QHash<int, QByteArray> NoteDocumentModel::roleNames() const {
  return {{KindRole, "kind"},
          {TextRole, "text"},
          {LineRole, "line"},
          {LevelRole, "level"},
          {ListDepthRole, "listDepth"},
          {QuoteDepthRole, "quoteDepth"},
          {MarkerRole, "marker"},
          {TaskRole, "task"},
          {CodeRole, "code"},
          {CellsRole, "cells"},
          {ColumnsRole, "columns"},
          {AlignmentsRole, "alignments"},
          {SourceRole, "source"},
          {AltRole, "alt"},
          {ImageWidthRole, "imageWidth"}};
}

void NoteDocumentModel::rebuild() {
  if (!m_shown) {
    m_stale = true;
    return;
  }
  m_stale = false;
  std::vector<Row> rows;
  QList<NoteHeading> headings;
  const QString path = m_session ? m_session->path() : QString();
  const int load = m_session ? m_session->load() : -1;
  const bool sameNote = load == m_documentLoad;
  if (!sameNote) {
    m_context.shownSpoilers.clear();
  }
  m_documentLoad = load;
  m_context.notePath = path;
  if (!path.isEmpty()) {
    const NoteContent &note = m_session->note();
    const MarkdownDocument document = MarkdownParser::parse(
        note.text, m_configuration && !m_configuration->inlineMath()
                       ? InlineMath::Off
                       : InlineMath::On);
    takeNote(note, document.frontmatter);
    headings = headingsOf(document);
    RowBuilder builder;
    builder.addAll(document.blocks);
    rows = builder.takeRows();
  }
  beginResetModel();
  m_headings = std::move(headings);
  m_rows = std::move(rows);
  renderRows();
  settleCurrentMatch();
  endResetModel();
  Q_EMIT rowsRebuilt(sameNote);
  Q_EMIT findChanged();
}

void NoteDocumentModel::takeNote(const NoteContent &note,
                                 const Frontmatter &frontmatter) {
  const Workspace *workspace = m_session->workspace();
  m_context.links = note.links;
  m_context.imageFiles.clear();
  for (const auto [source, file] : note.images.asKeyValueRange()) {
    m_context.imageFiles.insert(source, file.isEmpty() || workspace == nullptr
                                            ? QUrl()
                                            : workspace->fileUrl(file));
  }
  m_context.variables = {.frontmatter = frontmatter,
                         .id = note.metadata.noteId,
                         .title = note.metadata.title,
                         .fileName = nameOf(note.path),
                         .modified = note.file.stamp.modified,
                         .openCount = note.openCount,
                         .words = note.metadata.words,
                         .now = workspace != nullptr ? workspace->now()
                                                     : QDateTime()};
}

void NoteDocumentModel::setColor(QColor RichTextColors::*color,
                                 const QColor &value) {
  if (m_context.colors.*color == value) {
    return;
  }
  m_context.colors.*color = value;
  Q_EMIT colorsChanged();
  scheduleRender();
}

void NoteDocumentModel::scheduleRender() {
  if (m_renderScheduled) {
    return;
  }
  m_renderScheduled = true;
  QMetaObject::invokeMethod(this, &NoteDocumentModel::renderAll,
                            Qt::QueuedConnection);
}

void NoteDocumentModel::renderAll() {
  m_renderScheduled = false;
  if (m_rows.empty()) {
    return;
  }
  renderRows();
  Q_EMIT dataChanged(index(0), index(rowCount() - 1), {TextRole, CellsRole});
}

void NoteDocumentModel::renderRows() {
  int matches = 0;
  for (Row &row : m_rows) {
    row.firstMatch = matches;
    render(row);
    matches += row.matches;
  }
  m_matchCount = matches;
}

void NoteDocumentModel::renderRow(int row) {
  if (row < 0 || row >= rowCount()) {
    return;
  }
  render(m_rows.at(static_cast<std::size_t>(row)));
  Q_EMIT dataChanged(index(row), index(row), {TextRole, CellsRole});
}

void NoteDocumentModel::render(Row &row) const {
  QStringList html;
  html.reserve(row.texts.size());
  int spoiler = row.firstSpoiler;
  int matches = 0;
  for (const QList<InlineNode> &nodes : std::as_const(row.texts)) {
    const RenderedText text = renderText(
        nodes, {.spoiler = spoiler, .match = row.firstMatch + matches});
    html.append(text.html);
    spoiler = text.nextSpoiler;
    matches += text.matches;
  }
  row.matches = matches;
  switch (row.kind) {
  case Kind::Heading:
  case Kind::Text:
    row.html = html.value(0);
    break;
  case Kind::Footnote:
    row.html = html.join(u"<br/>"_s);
    break;
  case Kind::Table:
    row.cells = html;
    break;
  case Kind::Code:
  case Kind::Math:
    row.html = preHtml(html.value(0), m_context.codeFamily);
    break;
  case Kind::Contents:
    row.html = contentsHtml();
    break;
  case Kind::Image:
  case Kind::Rule:
    break;
  }
}

// With a search, the writer writes the nodes again to mark the matches in
// their plain text.
NoteDocumentModel::RenderedText
NoteDocumentModel::renderText(const QList<InlineNode> &nodes,
                              TextStart start) const {
  RichTextWriter writer(m_context, start.spoiler);
  writer.write(nodes);
  if (m_findText.isEmpty()) {
    return {.html = writer.html(),
            .nextSpoiler = writer.nextSpoiler(),
            .matches = 0};
  }
  const QList<TextMatch> matches =
      matchesIn(writer.plainText(), m_findText, m_currentMatch - start.match);
  if (matches.isEmpty()) {
    return {.html = writer.html(),
            .nextSpoiler = writer.nextSpoiler(),
            .matches = 0};
  }
  RichTextWriter marked(m_context, start.spoiler);
  marked.setMatches(matches);
  marked.write(nodes);
  return {.html = marked.html(),
          .nextSpoiler = marked.nextSpoiler(),
          .matches = static_cast<int>(matches.size())};
}

void NoteDocumentModel::settleCurrentMatch() {
  int current = m_currentMatch;
  if (m_findText.isEmpty() || m_matchCount == 0) {
    current = -1;
  } else if (current < 0 || current >= m_matchCount) {
    current = 0;
  }
  if (current == m_currentMatch) {
    return;
  }
  m_currentMatch = current;
  if (const int row = currentMatchRow(); row >= 0) {
    render(m_rows.at(static_cast<std::size_t>(row)));
  }
}

void NoteDocumentModel::moveCurrentMatch(int offset) {
  if (m_matchCount == 0) {
    return;
  }
  const int before = currentMatchRow();
  m_currentMatch = (m_currentMatch + offset + m_matchCount) % m_matchCount;
  const int after = currentMatchRow();
  renderRow(before);
  if (after != before) {
    renderRow(after);
  }
  Q_EMIT findChanged();
}

const NoteDocumentModel::Row &NoteDocumentModel::rowAt(int row) const {
  return m_rows.at(static_cast<std::size_t>(row));
}

int NoteDocumentModel::rowOf(int number, int Row::*first,
                             int Row::*count) const {
  const auto found = std::ranges::find_if(m_rows, [&](const Row &row) {
    return number >= row.*first && number < row.*first + row.*count;
  });
  return found == m_rows.cend()
             ? -1
             : static_cast<int>(std::distance(m_rows.cbegin(), found));
}

// TOC-01: each heading of the note, as a link to its line.
QString NoteDocumentModel::contentsHtml() const {
  if (m_headings.isEmpty()) {
    return {};
  }
  const int top = std::ranges::min(m_headings, {}, &NoteHeading::level).level;
  QString html;
  for (const NoteHeading &heading : m_headings) {
    html +=
        u"<p style=\"margin-top:0;margin-bottom:0;margin-left:%1px\">"_s.arg(
            (heading.level - top) * contentsIndent) +
        plainAnchor(
            viewerHref(ViewerLink::Kind::Line, QString::number(heading.line)),
            m_context.colors.link, heading.text) +
        u"</p>"_s;
  }
  return html;
}
