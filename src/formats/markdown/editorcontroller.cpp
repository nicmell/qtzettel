#include "editorcontroller.h"

#include "codefont.h"
#include "fileoperations.h"
#include "linkformatter.h"
#include "linkresolver.h"
#include "markdownformat.h"
#include "pickermodel.h"
#include "richtextwriter.h"
#include "textfile.h"
#include "triggerdetector.h"

#include <QChar>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QScopedValueRollback>
#include <QTextBlock>
#include <QTextCursor>
#include <QVariant>

#include <algorithm>
#include <chrono>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// The length of a text above which QQuickTextEdit::setText makes the text
// edit draw only the lines that show: QQUICKTEXT_LARGETEXT_THRESHOLD of Qt.
constexpr qsizetype largeText = 10'000;

// EDIT-01: the position of the cursor when edit mode opens `note`, in a text
// of `length` characters.
int firstCursorOf(const NoteContent &note, AppConfiguration::FirstCursor where,
                  int length) {
  switch (where) {
  case AppConfiguration::FirstCursor::End:
    return length;
  case AppConfiguration::FirstCursor::LastEdit:
    return std::clamp(note.editor.cursor, 0, length);
  case AppConfiguration::FirstCursor::Start:
  case AppConfiguration::FirstCursor::None:
    return 0;
  }
  return 0;
}

using Action = EditorActions::Action;

// TB-04: the markup around the text of a mark. Q-11 for underline.
std::optional<std::pair<QStringView, QStringView>> markupOf(Action action) {
  switch (action) {
  case Action::Bold:
    return std::pair{u"**", u"**"};
  case Action::Italic:
    return std::pair{u"*", u"*"};
  case Action::Strikethrough:
    return std::pair{u"~~", u"~~"};
  case Action::Highlight:
    return std::pair{u"==", u"=="};
  case Action::InlineCode:
    return std::pair{u"`", u"`"};
  case Action::Superscript:
    return std::pair{u"^", u"^"};
  case Action::Subscript:
    return std::pair{u"~", u"~"};
  case Action::Underline:
    return std::pair{u"<u>", u"</u>"};
  case Action::Spoiler:
    return std::pair{u"||", u"||"};
  case Action::Comment:
    return std::pair{u"<!-- ", u" -->"};
  default:
    return std::nullopt;
  }
}

constexpr int maxHeadingLevel = 6;
static_assert(static_cast<int>(Action::Heading6) -
                  static_cast<int>(Action::Heading1) + 1 ==
              maxHeadingLevel);

std::optional<int> headingLevelOf(Action action) {
  if (action == Action::NoHeading) {
    return 0;
  }
  const int level =
      static_cast<int>(action) - static_cast<int>(Action::Heading1) + 1;
  return level >= 1 && level <= maxHeadingLevel ? std::optional(level)
                                                : std::nullopt;
}

QRegularExpression patternOf(const QString &pattern, bool regex) {
  return regex ? QRegularExpression(pattern)
               : QRegularExpression(QRegularExpression::escape(pattern),
                                    QRegularExpression::CaseInsensitiveOption);
}

// The method of the TextEdit that does `action`, or null.
const char *editorMethodOf(Action action) {
  switch (action) {
  case Action::Undo:
    return "undo";
  case Action::Redo:
    return "redo";
  case Action::Cut:
    return "cut";
  case Action::Paste:
    return "paste";
  default:
    return nullptr;
  }
}

} // namespace

EditorController::EditorController(QObject *parent) : QObject(parent) {
  m_saver.setBytes([this]() -> std::optional<QByteArray> {
    if (!m_document || !keepsTheText()) {
      return std::nullopt;
    }
    // From here, a change of the document marks it modified again.
    m_document->setModified(false);
    auto bytes = encodeText(text(), m_textFile);
    return bytes ? std::optional(*std::move(bytes)) : std::nullopt;
  });
  m_saver.setInputOpen([this] {
    return m_editor && m_editor->property("inputMethodComposing").toBool();
  });
  connect(&m_saver, &DocumentSaver::stateChanged, this,
          &EditorController::stateChanged);
  connect(&m_saver, &DocumentSaver::conflictCopyChanged, this,
          &EditorController::updateReadOnly);
  // After a write, the note of the session is older than the write until the
  // read that documentChanged starts.
  connect(&m_saver, &DocumentSaver::settled, this, [this](bool wrote) {
    if (m_active && !wrote) {
      follow();
    }
  });
  connect(&m_saver, &DocumentSaver::notified, this,
          &EditorController::notified);
  connect(&m_saver, &DocumentSaver::failed, this, &EditorController::failed);
  // EDIT-04
  if (const auto *app =
          qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
    connect(app, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
              if (state != Qt::ApplicationActive && m_active) {
                storeState();
              }
            });
  }
}

NoteSession *EditorController::session() const { return m_session; }

void EditorController::setSession(NoteSession *session) {
  if (session == m_session) {
    return;
  }
  if (m_session) {
    disconnect(m_session, nullptr, this, nullptr);
  }
  m_session = session;
  if (m_session) {
    connect(m_session, &NoteSession::noteChanged, this,
            &EditorController::takeNote);
    connect(m_session, &NoteSession::workspaceChanged, this,
            &EditorController::takeWorkspace);
  }
  takeWorkspace();
  Q_EMIT sessionChanged();
}

void EditorController::takeWorkspace() {
  Workspace *workspace = m_session ? m_session->workspace() : nullptr;
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  m_saver.setWorkspace(workspace);
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this,
            &EditorController::updateReadOnly);
    connect(m_workspace, &Workspace::aboutToChangeDocument, this, [this] {
      if (m_active) {
        storeState();
      }
    });
  }
}

AppConfiguration *EditorController::configuration() const {
  return m_configuration;
}

void EditorController::setConfiguration(AppConfiguration *configuration) {
  if (configuration == m_configuration) {
    return;
  }
  m_configuration = configuration;
  m_saver.setConfiguration(configuration);
  Q_EMIT configurationChanged();
}

QQuickItem *EditorController::editor() const { return m_editor; }

void EditorController::setEditor(QQuickItem *editor) {
  if (editor == m_editor) {
    return;
  }
  if (m_document) {
    disconnect(m_document, nullptr, this, nullptr);
  }
  m_editor = editor;
  const auto *document =
      m_editor
          ? m_editor->property("textDocument").value<QQuickTextDocument *>()
          : nullptr;
  m_document = document != nullptr ? document->textDocument() : nullptr;
  if (m_document) {
    connect(m_document, &QTextDocument::contentsChanged, this,
            &EditorController::documentChanged);
    connect(m_document, &QTextDocument::contentsChange, this,
            // The order of QTextDocument::contentsChange.
            // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
            [this](int position, int removed, int added) {
              if (removed == 0) {
                detectTrigger({.start = position, .end = position + added});
              }
            });
  }
  m_textFile = {};
  m_saver.setDocument(-1, {}, std::make_shared<SaveChain>());
  Q_EMIT editorChanged();
}

bool EditorController::isActive() const { return m_active; }

void EditorController::setActive(bool active) {
  if (active == m_active) {
    return;
  }
  if (!active) {
    leave();
  }
  m_active = active;
  Q_EMIT activeChanged();
  if (!m_active) {
    return;
  }
  follow();
  if (m_editor && m_configuration &&
      m_configuration->firstCursor() != AppConfiguration::FirstCursor::None) {
    m_editor->forceActiveFocus();
  }
}

DocumentSaver::State EditorController::state() const { return m_saver.state(); }

bool EditorController::isLocked() const { return m_locked; }

void EditorController::setLocked(bool locked) {
  if (locked == m_locked) {
    return;
  }
  m_locked = locked;
  storeState();
  Q_EMIT lockedChanged();
  updateReadOnly();
}

bool EditorController::isReadOnly() const {
  return m_locked || !m_saver.conflictCopy().isEmpty() || !keepsTheText() ||
         isReading();
}

QString EditorController::conflictCopy() const {
  return m_saver.conflictCopy();
}

QString EditorController::notice() const {
  if (!m_textFile.lossless && !m_textFile.mixedLineEndings) {
    return tr("This note is not valid text, so it is read-only");
  }
  if (!keepsTheText()) {
    return tr("The editor would change the line breaks of this note, so it is "
              "read-only");
  }
  return {};
}

QFont EditorController::font() { return codeFont(); }

void EditorController::save() { m_saver.save(); }

void EditorController::leave() {
  m_saver.save();
  if (m_active) {
    storeState();
  }
}

void EditorController::openCopy() {
  if (m_workspace && !m_saver.conflictCopy().isEmpty()) {
    m_copyToOpen = m_saver.conflictCopy();
    m_workspace->setDocumentPath(m_copyToOpen);
  }
}

void EditorController::run(EditorActions::Action action) {
  if (!m_editor || !m_document) {
    return;
  }
  if (action == Action::Lock) {
    setLocked(!m_locked);
    return;
  }
  if (action == Action::Copy || action == Action::SelectAll) {
    QMetaObject::invokeMethod(m_editor,
                              action == Action::Copy ? "copy" : "selectAll");
    return;
  }
  if (isReadOnly()) {
    return;
  }
  if (const char *method = editorMethodOf(action)) {
    QMetaObject::invokeMethod(m_editor, method);
    return;
  }
  if (const std::optional<TextChange> change = changeFor(action)) {
    apply(*change);
  }
}

bool EditorController::continueList() {
  if (!m_editor || !m_document || isReadOnly() ||
      m_editor->property("inputMethodComposing").toBool()) {
    return false;
  }
  const TextRange selected = selection();
  if (selected.start != selected.end) {
    return false;
  }
  // The line alone, so that Enter in a long note copies no text.
  const QTextBlock block =
      m_document->findBlock(static_cast<int>(selected.start));
  std::optional<TextChange> change =
      TextOps::continueList(block.text(), selected.start - block.position());
  if (!change) {
    return false;
  }
  change->start += block.position();
  change->selection.start += block.position();
  change->selection.end += block.position();
  apply(*change);
  return true;
}

void EditorController::extract(const QString &title) {
  if (!m_document || !m_editor || isReadOnly()) {
    return;
  }
  const TextRange selected = selection();
  addLinkedNote(title,
                text().sliced(selected.start, selected.end - selected.start),
                selected);
}

void EditorController::replaceAll(const QString &pattern, bool regex,
                                  const QString &replacement) {
  if (!m_document || !m_editor || isReadOnly()) {
    return;
  }
  if (const std::optional<TextChange> change =
          TextOps::replaceAll(text(), patternOf(pattern, regex), replacement)) {
    apply(*change);
  }
}

void EditorController::replace(const QString &pattern, bool regex,
                               const QString &replacement) {
  if (!m_document || !m_editor || isReadOnly() || pattern.isEmpty()) {
    return;
  }
  const TextRange selected = selection();
  const QString chosen =
      text().sliced(selected.start, selected.end - selected.start);
  const QRegularExpressionMatch match =
      patternOf(pattern, regex).matchView(chosen);
  if (!chosen.isEmpty() && match.hasMatch() && match.capturedStart() == 0 &&
      match.capturedLength() == chosen.size()) {
    apply(TextOps::insert({}, selected, replacement));
  }
  find(pattern, regex, false);
}

bool EditorController::find(const QString &pattern, bool regex, bool backward) {
  if (!m_document || !m_editor || pattern.isEmpty()) {
    return false;
  }
  const QRegularExpression expression = patternOf(pattern, regex);
  if (!expression.isValid()) {
    return false;
  }
  const TextRange selected = selection();
  const QTextDocument::FindFlags flags =
      backward ? QTextDocument::FindBackward : QTextDocument::FindFlags();
  QTextCursor found = m_document->find(
      expression, static_cast<int>(backward ? selected.start : selected.end),
      flags);
  if (found.isNull()) {
    found = m_document->find(
        expression, backward ? m_document->characterCount() - 1 : 0, flags);
  }
  if (found.isNull()) {
    return false;
  }
  QMetaObject::invokeMethod(m_editor, "select",
                            Q_ARG(int, found.selectionStart()),
                            Q_ARG(int, found.selectionEnd()));
  return true;
}

void EditorController::insertPick(int start, const QString &text) {
  if (!m_document || !m_editor || isReadOnly()) {
    return;
  }
  const int cursor = cursorPosition();
  apply(TextOps::insert(
      {}, {.start = std::min(start, cursor), .end = std::max(start, cursor)},
      text));
}

void EditorController::linkNewNote(int start, const QString &title) {
  if (!m_document || !m_editor || isReadOnly()) {
    return;
  }
  const int cursor = cursorPosition();
  addLinkedNote(
      title, std::nullopt,
      {.start = std::min(start, cursor), .end = std::max(start, cursor)});
}

void EditorController::insertLink(const QString &text, const QString &target) {
  if (!m_document || !m_editor || isReadOnly()) {
    return;
  }
  apply(TextOps::insert({}, selection(),
                        LinkFormatter::markdownLink(text, target)));
}

QString EditorController::linkAt(int position) const {
  if (!m_document) {
    return {};
  }
  static const QRegularExpression links(
      uR"(\[\[([^\]|]+)(?:\|[^\]]*)?\]\]|\[[^\]]*\]\(([^)\s]+)[^)]*\))"_s);
  const QTextBlock block = m_document->findBlock(position);
  const qsizetype column = position - block.position();
  const QString line = block.text();
  for (const QRegularExpressionMatch &match : links.globalMatch(line)) {
    if (column < match.capturedStart() || column > match.capturedEnd()) {
      continue;
    }
    const QString target =
        match.hasCaptured(1) ? match.captured(1) : match.captured(2);
    return hasUriScheme(target) ? target
                                : viewerHref(ViewerLink::Kind::Link, target);
  }
  return {};
}

int EditorController::lineAt(int position) const {
  if (!m_document) {
    return 0;
  }
  const QTextBlock block = m_document->findBlock(position);
  return block.isValid() ? block.blockNumber()
                         : m_document->lastBlock().blockNumber();
}

int EditorController::positionOfLine(int line) const {
  if (!m_document) {
    return 0;
  }
  const QTextBlock block = m_document->findBlockByNumber(std::max(line, 0));
  return block.isValid() ? block.position()
                         : m_document->lastBlock().position();
}

void EditorController::takeNote() {
  updateReadOnly();
  // A read again, a save, a rename or a move. The saver took the path.
  if (m_session->load() == m_saver.load()) {
    if (m_active) {
      follow();
    }
    return;
  }
  // The text that the user typed during the read goes to the note that showed.
  m_saver.save();
  const NoteContent &note = m_session->note();
  const bool edit = !note.path.isEmpty() &&
                    (note.path == m_copyToOpen ||
                     (m_configuration && m_configuration->opensInEditMode()));
  m_copyToOpen.clear();
  if (edit && m_active) {
    follow();
    return;
  }
  setActive(edit);
}

void EditorController::follow() {
  if (!m_session || !m_document) {
    return;
  }
  const NoteContent &note = m_session->note();
  if (m_session->load() != m_saver.load()) {
    load(note);
    return;
  }
  if (m_saver.file().path.isEmpty() || m_saver.isSaving()) {
    return;
  }
  const QString saved = decodeText(m_saver.file().bytes).text;
  if (note.text == saved) {
    m_textFile = static_cast<const TextFile &>(note.file);
    m_saver.takeRead(note.file.stamp, note.bytes);
    return;
  }
  // NOTE-19: a changed text keeps its read, so that its next save makes the
  // conflict copy.
  if (!differsFrom(saved)) {
    reload(note);
  }
}

void EditorController::load(const NoteContent &note) {
  m_textFile = static_cast<const TextFile &>(note.file);
  m_saver.setDocument(m_session->load(),
                      {.repository = m_session->repository(),
                       .path = note.path,
                       .stamp = note.file.stamp,
                       .bytes = note.bytes},
                      m_session->chain());
  m_locked = note.editor.locked;
  putText(note.text);
  if (m_configuration) {
    placeCursor(firstCursorOf(note, m_configuration->firstCursor(),
                              m_document->characterCount() - 1));
  }
  Q_EMIT lockedChanged();
  updateReadOnly();
}

void EditorController::reload(const NoteContent &note) {
  const QTextBlock cursorBlock = m_document->findBlock(cursorPosition());
  const int line = cursorBlock.blockNumber();
  const int column = cursorPosition() - cursorBlock.position();
  m_textFile = static_cast<const TextFile &>(note.file);
  m_saver.takeRead(note.file.stamp, note.bytes);
  putText(note.text);
  const QTextBlock block = m_document->findBlockByNumber(
      std::min(line, m_document->blockCount() - 1));
  placeCursor(block.position() + std::min(column, block.length() - 1));
  updateReadOnly();
  m_saver.changed(false);
}

void EditorController::putText(const QString &text) {
  // NFR-06: the flag that the setter of `text` sets. That setter skips a text
  // equal to the shown one, and so keeps the undo history of the note before.
  if (m_editor) {
    m_editor->setFlag(QQuickItem::ItemObservesViewport,
                      text.size() > largeText);
  }
  {
    const QScopedValueRollback loading(m_loading, true);
    m_document->setPlainText(text);
  }
  m_document->setModified(false);
  m_exact = this->text() == text;
}

void EditorController::documentChanged() {
  if (!m_loading) {
    m_saver.changed(m_document->isModified());
  }
}

void EditorController::detectTrigger(TextRange inserted) {
  if (m_loading || !m_editor || !m_configuration ||
      !m_configuration->triggers() ||
      m_editor->property("inputMethodComposing").toBool()) {
    return;
  }
  const auto end = static_cast<int>(inserted.end);
  const QTextBlock block = m_document->findBlock(end);
  const std::optional<Trigger> trigger = TriggerDetector::triggerOf(
      QStringView(block.text()).first(end - block.position()),
      inserted.end - inserted.start);
  if (trigger) {
    Q_EMIT triggered(static_cast<int>(PickerModel::kindOf(*trigger)),
                     end - static_cast<int>(TriggerDetector::length));
  }
}

void EditorController::addLinkedNote(const QString &title,
                                     const std::optional<QString> &text,
                                     TextRange range) {
  if (!m_workspace || !m_configuration) {
    return;
  }
  const QString held =
      this->text().sliced(range.start, range.end - range.start);
  const QString from = m_saver.file().path;
  const QString folder = parentOf(from);
  const QString formatId = MarkdownFormat().id();
  QFuture<std::expected<QString, QString>> added =
      text ? m_workspace->addFile(folder,
                                  m_workspace->newFileName(formatId, title),
                                  text->toUtf8())
           : m_workspace->work<QString>(
                 m_saver.file().repository,
                 [note = NewNote{.folder = folder, .title = title},
                  now = m_workspace->now()](DocumentWork &work) {
                   auto path = createNote(*work.files, note,
                                          work.repository->properties, now);
                   if (path) {
                     work.written.append(*path);
                   }
                   return path;
                 });
  added.then(this, [this, title, held, from, range, load = m_saver.load()](
                       const std::expected<QString, QString> &path) {
    if (!path) {
      Q_EMIT failed(path.error());
      return;
    }
    const QString current = this->text();
    if (load != m_saver.load() || isReadOnly() || range.end > current.size() ||
        current.sliced(range.start, range.end - range.start) != held) {
      return;
    }
    apply(TextOps::insert(
        {}, range,
        LinkFormatter::noteLink({.path = *path, .title = title}, from,
                                m_configuration->linkFormat(),
                                m_configuration->linksFromRoot())));
  });
}

void EditorController::storeState() {
  // The state of a note of another repository went before the switch.
  const SavedFile &note = m_saver.file();
  if (m_session && m_workspace && !note.path.isEmpty() &&
      note.repository == QUuid::fromString(m_workspace->repositoryId())) {
    m_session->setEditorState(note.path,
                              {.cursor = cursorPosition(), .locked = m_locked});
  }
}

void EditorController::updateReadOnly() {
  const int cursor = cursorPosition();
  Q_EMIT readOnlyChanged();
  // A TextEdit moves its cursor to the end at each change of readOnly (Qt
  // 6.12).
  if (cursorPosition() != cursor) {
    placeCursor(cursor);
  }
}

void EditorController::placeCursor(int position) {
  if (m_editor) {
    m_editor->setProperty("cursorPosition", position);
  }
}

TextRange EditorController::selection() const {
  return {.start = m_editor->property("selectionStart").toInt(),
          .end = m_editor->property("selectionEnd").toInt()};
}

std::optional<TextChange>
EditorController::changeFor(EditorActions::Action action) const {
  const QString text = this->text();
  const TextRange selected = selection();
  if (const auto markup = markupOf(action)) {
    return TextOps::wrap(text, selected, markup->first, markup->second);
  }
  if (const std::optional<int> level = headingLevelOf(action)) {
    return TextOps::setHeading(text, selected, *level);
  }
  switch (action) {
  case Action::CodeBlock:
    return TextOps::wrapInCodeBlock(text, selected);
  case Action::Quote:
    return TextOps::toggleQuote(text, selected);
  case Action::Task:
    return TextOps::toggleTask(text, selected);
  case Action::OrderedList:
    return TextOps::toggleList(text, selected, ListKind::Ordered);
  case Action::BulletList:
    return TextOps::toggleList(text, selected, ListKind::Bullet);
  case Action::TickAll:
    return TextOps::setAllTasks(text, selected, true);
  case Action::UntickAll:
    return TextOps::setAllTasks(text, selected, false);
  case Action::Table:
    return TextOps::insertTable(text, selected);
  case Action::Indent:
    return TextOps::indent(text, selected);
  case Action::Outdent:
    return TextOps::outdent(text, selected);
  default:
    return std::nullopt;
  }
}

void EditorController::apply(const TextChange &change) {
  QTextCursor cursor(m_document);
  cursor.beginEditBlock();
  cursor.setPosition(static_cast<int>(change.start));
  cursor.setPosition(static_cast<int>(change.start + change.length),
                     QTextCursor::KeepAnchor);
  cursor.insertText(change.text);
  cursor.endEditBlock();
  QMetaObject::invokeMethod(
      m_editor, "select", Q_ARG(int, static_cast<int>(change.selection.start)),
      Q_ARG(int, static_cast<int>(change.selection.end)));
}

int EditorController::cursorPosition() const {
  return m_editor ? m_editor->property("cursorPosition").toInt() : 0;
}

QString EditorController::text() const {
  if (!m_document) {
    return {};
  }
  QString text = m_document->toRawText();
  text.replace(QChar::ParagraphSeparator, u'\n');
  return text;
}

bool EditorController::differsFrom(const QString &text) const {
  if (!m_document) {
    return false;
  }
  // The document counts the end of its last line too.
  return m_document->characterCount() - 1 != text.size() ||
         this->text() != text;
}

bool EditorController::keepsTheText() const {
  return m_textFile.lossless && m_exact;
}

bool EditorController::isReading() const {
  return m_session && m_workspace &&
         m_workspace->documentLoad() != m_session->load();
}
