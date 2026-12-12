#include "editorcontroller.h"

#include "codefont.h"

#include <QChar>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQuickTextDocument>
#include <QScopedValueRollback>
#include <QTextBlock>
#include <QTextCursor>
#include <QVariant>

#include <algorithm>
#include <chrono>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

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
  m_autoSave.setSingleShot(true);
  connect(&m_autoSave, &QTimer::timeout, this, &EditorController::autoSave);
  // EDIT-04
  if (const auto *app =
          qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
    connect(app, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
              if (state != Qt::ApplicationActive) {
                leave();
              }
            });
  }
}

Workspace *EditorController::workspace() const { return m_workspace; }

void EditorController::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::noteChanged, this,
            &EditorController::takeNote);
    connect(m_workspace, &Workspace::aboutToChangeNote, this,
            &EditorController::leave);
  }
  Q_EMIT workspaceChanged();
}

AppConfiguration *EditorController::configuration() const {
  return m_configuration;
}

void EditorController::setConfiguration(AppConfiguration *configuration) {
  if (configuration == m_configuration) {
    return;
  }
  m_configuration = configuration;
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
  }
  m_note = {};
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

EditorController::State EditorController::state() const { return m_state; }

bool EditorController::isLocked() const { return m_locked; }

void EditorController::setLocked(bool locked) {
  if (locked == m_locked) {
    return;
  }
  m_locked = locked;
  storeState();
  Q_EMIT lockedChanged();
  Q_EMIT readOnlyChanged();
}

bool EditorController::isReadOnly() const {
  return m_locked || !m_conflictCopy.isEmpty() || !keepsTheText();
}

QString EditorController::conflictCopy() const { return m_conflictCopy; }

QString EditorController::notice() const {
  if (!m_note.file.lossless) {
    return tr("This note is not valid text, so it is read-only");
  }
  if (!m_exact) {
    return tr("The editor would change the line breaks of this note, so it is "
              "read-only");
  }
  return {};
}

QFont EditorController::font() { return codeFont(); }

void EditorController::save() {
  if (!m_workspace || !m_document || m_note.path.isEmpty() ||
      !m_conflictCopy.isEmpty() || !keepsTheText()) {
    return;
  }
  m_autoSave.stop();
  const QString current = text();
  if (current == (m_saving > 0 ? m_sentText : m_note.savedText)) {
    return;
  }
  ++m_saving;
  m_sentText = current;
  updateState();
  const NoteEdit edit{
      .path = m_note.path, .text = current, .file = m_note.file};
  m_workspace->saveNote(edit).then(
      this,
      [this, edit, load = m_note.load](
          const std::expected<std::variant<NoteStamp, ConflictCopy>, QString>
              &result) { takeResult(edit, load, result); });
}

void EditorController::leave() {
  save();
  if (m_active) {
    storeState();
  }
}

void EditorController::openCopy() {
  if (m_workspace && !m_conflictCopy.isEmpty()) {
    m_copyToOpen = m_conflictCopy;
    m_workspace->setNotePath(m_conflictCopy);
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
  const NoteContent &note = m_workspace->note();
  // A read again, a save, a rename or a move.
  if (m_workspace->noteLoad() == m_note.load) {
    m_note.path = note.path;
    if (m_active) {
      follow();
    }
    return;
  }
  // The text that the user typed after the last leave.
  save();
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
  if (!m_workspace || !m_document) {
    return;
  }
  const NoteContent &note = m_workspace->note();
  if (m_workspace->noteLoad() != m_note.load) {
    load(note);
    return;
  }
  if (m_note.path.isEmpty() || m_saving > 0) {
    return;
  }
  if (note.text == m_note.savedText) {
    m_note.file = note.file;
    return;
  }
  // NOTE-19: a changed text keeps its read, so that its next save makes the
  // conflict copy.
  if (!differsFrom(m_note.savedText)) {
    reload(note);
  }
}

void EditorController::load(const NoteContent &note) {
  m_autoSave.stop();
  m_note = {.load = m_workspace->noteLoad(),
            .path = note.path,
            .file = note.file,
            .savedText = note.text};
  m_saving = 0;
  m_sentText.clear();
  m_conflictCopy.clear();
  m_failed = false;
  m_locked = note.editor.locked;
  putText(note.text);
  if (m_configuration) {
    placeCursor(firstCursorOf(note, m_configuration->firstCursor(),
                              m_document->characterCount() - 1));
  }
  Q_EMIT lockedChanged();
  Q_EMIT readOnlyChanged();
  updateState();
}

void EditorController::reload(const NoteContent &note) {
  const QTextBlock cursorBlock = m_document->findBlock(cursorPosition());
  const int line = cursorBlock.blockNumber();
  const int column = cursorPosition() - cursorBlock.position();
  m_note.file = note.file;
  m_note.savedText = note.text;
  putText(note.text);
  const QTextBlock block = m_document->findBlockByNumber(
      std::min(line, m_document->blockCount() - 1));
  placeCursor(block.position() + std::min(column, block.length() - 1));
  Q_EMIT readOnlyChanged();
  updateState();
}

void EditorController::putText(const QString &text) {
  {
    const QScopedValueRollback loading(m_loading, true);
    m_document->setPlainText(text);
  }
  m_exact = this->text() == text;
}

void EditorController::takeResult(
    const NoteEdit &edit, int load,
    const std::expected<std::variant<NoteStamp, ConflictCopy>, QString>
        &result) {
  if (load != m_note.load) {
    if (!result) {
      Q_EMIT failed(result.error());
    }
    return;
  }
  --m_saving;
  if (!result) {
    m_failed = true;
    Q_EMIT failed(result.error());
  } else if (const auto *copy = std::get_if<ConflictCopy>(&*result)) {
    m_conflictCopy = copy->path;
    Q_EMIT readOnlyChanged();
  } else {
    m_failed = false;
    m_note.savedText = edit.text;
    // A save on its way starts from the stamp that it knows, and the worker
    // takes it as the stamp of the save before it.
    if (m_saving == 0) {
      m_note.file.stamp = std::get<NoteStamp>(*result);
    }
  }
  if (m_saving == 0 && m_active) {
    follow();
  }
  updateState();
}

void EditorController::documentChanged() {
  if (m_loading || m_note.path.isEmpty()) {
    return;
  }
  const bool changed = differsFrom(m_note.savedText);
  if (changed && m_configuration && m_configuration->autoSave()) {
    m_autoSave.start(
        std::chrono::milliseconds(m_configuration->autoSavePause()));
  }
  setState(stateFor(changed));
}

void EditorController::autoSave() {
  if (!m_configuration || !m_configuration->autoSave()) {
    return;
  }
  if (m_editor && m_editor->property("inputMethodComposing").toBool()) {
    m_autoSave.start();
    return;
  }
  save();
}

void EditorController::storeState() {
  if (m_workspace && !m_note.path.isEmpty()) {
    m_workspace->setEditorState(
        m_note.path, {.cursor = cursorPosition(), .locked = m_locked});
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
  return m_note.file.lossless && m_exact;
}

EditorController::State EditorController::stateFor(bool changed) const {
  if (!m_conflictCopy.isEmpty()) {
    return State::Conflict;
  }
  if (m_saving > 0) {
    return State::Saving;
  }
  if (m_failed) {
    return State::Error;
  }
  return changed ? State::Changed : State::Clean;
}

void EditorController::setState(State state) {
  if (state != m_state) {
    m_state = state;
    Q_EMIT stateChanged();
  }
}

void EditorController::updateState() {
  setState(stateFor(!m_note.path.isEmpty() && differsFrom(m_note.savedText)));
}
