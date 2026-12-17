#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// TB-01 and KBD-01: the built-in actions of edit mode, each with its name, its
// icon, its group and its shortcut, in one table that the toolbar, its groups,
// the menus and the shortcuts read. As a model, the rows of one group.
class EditorActions : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  // The group whose members are the rows, or None for the buttons of the
  // toolbar.
  Q_PROPERTY(Action group READ group WRITE setGroup NOTIFY rowsChanged FINAL)
  // True for a row for each action with a shortcut, whatever its group.
  Q_PROPERTY(bool withShortcuts READ withShortcuts WRITE setWithShortcuts NOTIFY
                 rowsChanged FINAL)

public:
  enum class Action {
    None,
    // The groups of the toolbar.
    Headings,
    Markdown,
    Blocks,
    Clipboard,
    Links,
    // TB-04
    Bold,
    Italic,
    Strikethrough,
    Highlight,
    InlineCode,
    CodeBlock,
    Superscript,
    Subscript,
    Underline,
    Spoiler,
    Comment,
    Heading1,
    Heading2,
    Heading3,
    Heading4,
    Heading5,
    Heading6,
    NoHeading,
    Task,
    OrderedList,
    BulletList,
    Quote,
    TickAll,
    UntickAll,
    Table,
    Undo,
    Redo,
    Cut,
    Copy,
    Paste,
    SelectAll,
    // EDIT-15: the pickers of the triggers.
    NoteLink,
    Tag,
    Author,
    Snippets,
    // The link dialog.
    Link,
    // LINK-15
    Extract,
    FindReplace,
    // EDIT-02
    Lock,
    // EDIT-14
    FocusMode,
    // Tab and Shift+Tab, with no button.
    Indent,
    Outdent,
  };
  Q_ENUM(Action)

  enum Role {
    ActionRole = Qt::UserRole + 1,
    NameRole,
    IconRole,
    // A QKeySequence::StandardKey, or the keys as portable text.
    ShortcutRole,
    // The keys as the platform writes them, or an empty text.
    ShortcutTextRole,
    IsGroupRole,
    // The column count of the grid of a group.
    ColumnsRole,
  };

  explicit EditorActions(QObject *parent = nullptr);

  [[nodiscard]] Action group() const;
  void setGroup(Action group);
  [[nodiscard]] bool withShortcuts() const;
  void setWithShortcuts(bool shortcuts);

  Q_INVOKABLE [[nodiscard]] static QString nameOf(EditorActions::Action action);
  // The first key sequence of the shortcut of `action`.
  [[nodiscard]] static QKeySequence shortcutOf(Action action);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void rowsChanged();

private:
  void selectRows();

  Action m_group = Action::None;
  bool m_withShortcuts = false;
  // Rows of the table of actions.
  QList<int> m_rows;
};
