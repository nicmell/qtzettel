#include "editoractions.h"

#include <QCoreApplication>
#include <QLatin1StringView>

#include <algorithm>
#include <array>
#include <cstddef>

using namespace Qt::StringLiterals;

namespace {

using Action = EditorActions::Action;

struct ActionRow {
  Action action;
  // The group of the action, or None for a button of the toolbar.
  Action group;
  const char *name;
  // A Phosphor icon.
  const char *icon;
  QKeySequence::StandardKey standardKey;
  // The keys of an action with no standard key, as portable text.
  const char *keys;
};

constexpr QKeySequence::StandardKey noKey = QKeySequence::UnknownKey;

// The rows of a group come in the order of its grid, and the other rows in
// the order of the toolbar.
constexpr std::array actionRows{
    ActionRow{.action = Action::Headings,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Headings"),
              .icon = "text-h",
              .standardKey = noKey,
              .keys = ""},
    ActionRow{.action = Action::Bold,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Bold"),
              .icon = "text-b",
              .standardKey = QKeySequence::Bold,
              .keys = ""},
    ActionRow{.action = Action::Italic,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Italic"),
              .icon = "text-italic",
              .standardKey = QKeySequence::Italic,
              .keys = ""},
    ActionRow{.action = Action::Markdown,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Markdown"),
              .icon = "text-aa",
              .standardKey = noKey,
              .keys = ""},
    ActionRow{.action = Action::NoteLink,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Note link"),
              .icon = "brackets-square",
              .standardKey = noKey,
              .keys = "Ctrl+K"},
    ActionRow{.action = Action::Tag,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Tag"),
              .icon = "hash",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+G"},
    ActionRow{.action = Action::Author,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Author"),
              .icon = "at",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+A"},
    ActionRow{.action = Action::Links,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Links"),
              .icon = "link",
              .standardKey = noKey,
              .keys = ""},
    ActionRow{.action = Action::Task,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Checkbox"),
              .icon = "check-square",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+C"},
    ActionRow{.action = Action::OrderedList,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Numbered list"),
              .icon = "list-numbers",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+O"},
    ActionRow{.action = Action::BulletList,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Bulleted list"),
              .icon = "list-bullets",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+B"},
    ActionRow{.action = Action::Blocks,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Blocks"),
              .icon = "squares-four",
              .standardKey = noKey,
              .keys = ""},
    ActionRow{.action = Action::Undo,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Undo"),
              .icon = "arrow-u-up-left",
              .standardKey = QKeySequence::Undo,
              .keys = ""},
    ActionRow{.action = Action::Redo,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Redo"),
              .icon = "arrow-u-up-right",
              .standardKey = QKeySequence::Redo,
              .keys = ""},
    ActionRow{.action = Action::Clipboard,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Clipboard"),
              .icon = "clipboard",
              .standardKey = noKey,
              .keys = ""},
    ActionRow{.action = Action::FindReplace,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Find and replace"),
              .icon = "magnifying-glass",
              .standardKey = QKeySequence::Find,
              .keys = ""},
    ActionRow{.action = Action::Snippets,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Snippets"),
              .icon = "brackets-curly",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+S"},
    ActionRow{.action = Action::Lock,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Lock editing"),
              .icon = "lock-simple",
              .standardKey = noKey,
              .keys = "Ctrl+Shift+L"},
    ActionRow{.action = Action::FocusMode,
              .group = Action::None,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Focus mode"),
              .icon = "corners-out",
              .standardKey = noKey,
              .keys = "Ctrl+Shift+M"},
    ActionRow{.action = Action::Heading1,
              .group = Action::Headings,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Heading 1"),
              .icon = "text-h-one",
              .standardKey = noKey,
              .keys = "Ctrl+1"},
    ActionRow{.action = Action::Heading2,
              .group = Action::Headings,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Heading 2"),
              .icon = "text-h-two",
              .standardKey = noKey,
              .keys = "Ctrl+2"},
    ActionRow{.action = Action::Heading3,
              .group = Action::Headings,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Heading 3"),
              .icon = "text-h-three",
              .standardKey = noKey,
              .keys = "Ctrl+3"},
    ActionRow{.action = Action::Heading4,
              .group = Action::Headings,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Heading 4"),
              .icon = "text-h-four",
              .standardKey = noKey,
              .keys = "Ctrl+4"},
    ActionRow{.action = Action::Heading5,
              .group = Action::Headings,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Heading 5"),
              .icon = "text-h-five",
              .standardKey = noKey,
              .keys = "Ctrl+5"},
    ActionRow{.action = Action::Heading6,
              .group = Action::Headings,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Heading 6"),
              .icon = "text-h-six",
              .standardKey = noKey,
              .keys = "Ctrl+6"},
    ActionRow{.action = Action::NoHeading,
              .group = Action::Headings,
              .name = QT_TRANSLATE_NOOP("EditorActions", "No heading"),
              .icon = "text-t",
              .standardKey = noKey,
              .keys = "Ctrl+0"},
    ActionRow{.action = Action::Strikethrough,
              .group = Action::Markdown,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Strikethrough"),
              .icon = "text-strikethrough",
              .standardKey = noKey,
              .keys = "Ctrl+Shift+X"},
    ActionRow{.action = Action::Highlight,
              .group = Action::Markdown,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Highlight"),
              .icon = "highlighter",
              .standardKey = noKey,
              .keys = "Ctrl+Shift+H"},
    ActionRow{.action = Action::InlineCode,
              .group = Action::Markdown,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Inline code"),
              .icon = "code",
              .standardKey = noKey,
              .keys = "Ctrl+Shift+C"},
    ActionRow{.action = Action::CodeBlock,
              .group = Action::Markdown,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Code block"),
              .icon = "code-block",
              .standardKey = noKey,
              .keys = "Ctrl+Shift+K"},
    ActionRow{.action = Action::Superscript,
              .group = Action::Markdown,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Superscript"),
              .icon = "text-superscript",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+U"},
    ActionRow{.action = Action::Subscript,
              .group = Action::Markdown,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Subscript"),
              .icon = "text-subscript",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+D"},
    ActionRow{.action = Action::Underline,
              .group = Action::Markdown,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Underline"),
              .icon = "text-underline",
              .standardKey = QKeySequence::Underline,
              .keys = ""},
    ActionRow{.action = Action::Spoiler,
              .group = Action::Markdown,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Spoiler"),
              .icon = "eye-closed",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+H"},
    ActionRow{.action = Action::Comment,
              .group = Action::Markdown,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Comment"),
              .icon = "chat-centered-dots",
              .standardKey = noKey,
              .keys = "Ctrl+/"},
    ActionRow{.action = Action::Quote,
              .group = Action::Blocks,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Quote"),
              .icon = "quotes",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+Q"},
    ActionRow{.action = Action::TickAll,
              .group = Action::Blocks,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Tick all tasks"),
              .icon = "checks",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+X"},
    ActionRow{.action = Action::UntickAll,
              .group = Action::Blocks,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Untick all tasks"),
              .icon = "square",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+Shift+X"},
    ActionRow{.action = Action::Table,
              .group = Action::Blocks,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Table"),
              .icon = "table",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+T"},
    ActionRow{.action = Action::Cut,
              .group = Action::Clipboard,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Cut"),
              .icon = "scissors",
              .standardKey = QKeySequence::Cut,
              .keys = ""},
    ActionRow{.action = Action::Copy,
              .group = Action::Clipboard,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Copy"),
              .icon = "copy",
              .standardKey = QKeySequence::Copy,
              .keys = ""},
    ActionRow{.action = Action::Paste,
              .group = Action::Clipboard,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Paste"),
              .icon = "clipboard-text",
              .standardKey = QKeySequence::Paste,
              .keys = ""},
    ActionRow{.action = Action::SelectAll,
              .group = Action::Clipboard,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Select all"),
              .icon = "selection-all",
              .standardKey = QKeySequence::SelectAll,
              .keys = ""},
    ActionRow{.action = Action::Link,
              .group = Action::Links,
              .name = QT_TRANSLATE_NOOP("EditorActions", "Link"),
              .icon = "link",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+L"},
    ActionRow{.action = Action::Extract,
              .group = Action::Links,
              .name =
                  QT_TRANSLATE_NOOP("EditorActions", "Extract to a new note"),
              .icon = "file-plus",
              .standardKey = noKey,
              .keys = "Ctrl+Alt+E"},
};

bool isGroup(Action action) {
  return action == Action::Headings || action == Action::Markdown ||
         action == Action::Blocks || action == Action::Clipboard ||
         action == Action::Links;
}

int columnsOf(Action group) {
  switch (group) {
  case Action::Headings:
    return 4;
  case Action::Markdown:
    return 3;
  default:
    return 2;
  }
}

const ActionRow *rowOf(Action action) {
  const auto *found = std::ranges::find(actionRows, action, &ActionRow::action);
  return found == actionRows.cend() ? nullptr : found;
}

} // namespace

EditorActions::EditorActions(QObject *parent) : QAbstractListModel(parent) {
  selectRows();
}

EditorActions::Action EditorActions::group() const { return m_group; }

void EditorActions::setGroup(Action group) {
  if (group == m_group) {
    return;
  }
  m_group = group;
  selectRows();
  Q_EMIT rowsChanged();
}

bool EditorActions::withShortcuts() const { return m_withShortcuts; }

void EditorActions::setWithShortcuts(bool shortcuts) {
  if (shortcuts == m_withShortcuts) {
    return;
  }
  m_withShortcuts = shortcuts;
  selectRows();
  Q_EMIT rowsChanged();
}

QString EditorActions::nameOf(Action action) {
  const ActionRow *row = rowOf(action);
  return row != nullptr
             ? QCoreApplication::translate("EditorActions", row->name)
             : QString();
}

QKeySequence EditorActions::shortcutOf(Action action) {
  const ActionRow *row = rowOf(action);
  if (row == nullptr) {
    return {};
  }
  if (row->standardKey != noKey) {
    return {row->standardKey};
  }
  return QKeySequence::fromString(QLatin1StringView(row->keys),
                                  QKeySequence::PortableText);
}

int EditorActions::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant EditorActions::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const ActionRow &row =
      actionRows.at(static_cast<std::size_t>(m_rows.at(index.row())));
  switch (role) {
  case ActionRole:
    return static_cast<int>(row.action);
  case NameRole:
    return nameOf(row.action);
  case IconRole:
    return u"icons/%1.svg"_s.arg(QLatin1StringView(row.icon));
  case ShortcutRole:
    return row.standardKey != noKey
               ? QVariant(static_cast<int>(row.standardKey))
               : QVariant(QString::fromLatin1(row.keys));
  case ShortcutTextRole:
    return shortcutOf(row.action).toString(QKeySequence::NativeText);
  case IsGroupRole:
    return isGroup(row.action);
  case ColumnsRole:
    return columnsOf(row.action);
  default:
    return {};
  }
}

QHash<int, QByteArray> EditorActions::roleNames() const {
  return {{ActionRole, "actionId"},
          {NameRole, "name"},
          {IconRole, "iconSource"},
          {ShortcutRole, "shortcut"},
          {ShortcutTextRole, "shortcutText"},
          {IsGroupRole, "isGroup"},
          {ColumnsRole, "columns"}};
}

void EditorActions::selectRows() {
  beginResetModel();
  m_rows.clear();
  for (std::size_t index = 0; index < actionRows.size(); ++index) {
    const ActionRow &row = actionRows.at(index);
    if (m_withShortcuts ? !isGroup(row.action) : row.group == m_group) {
      m_rows.append(static_cast<int>(index));
    }
  }
  endResetModel();
}
