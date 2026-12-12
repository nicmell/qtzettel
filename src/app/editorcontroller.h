#pragma once

#include "appconfiguration.h"
#include "editoractions.h"
#include "notestore.h"
#include "textops.h"
#include "workspace.h"

#include <QFont>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QString>
#include <QTextDocument>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>
#include <optional>
#include <variant>

// NOTE-02 and EDIT-03: edit mode of the note pane. Puts the open note of the
// workspace into a TextEdit, saves its changes on the worker of the workspace,
// and keeps the cursor and the lock of each note.
class EditorController : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)
  // The TextEdit or the TextArea that shows the text.
  Q_PROPERTY(QQuickItem *editor READ editor WRITE setEditor NOTIFY editorChanged
                 REQUIRED FINAL)
  // True in edit mode. Another note opens in the mode of the configuration.
  Q_PROPERTY(
      bool active READ isActive WRITE setActive NOTIFY activeChanged FINAL)
  Q_PROPERTY(State state READ state NOTIFY stateChanged FINAL)
  // EDIT-02: the user locked the note against changes.
  Q_PROPERTY(
      bool locked READ isLocked WRITE setLocked NOTIFY lockedChanged FINAL)
  // The text takes no change: the note is locked, its last save went to a
  // conflict copy, or the editor cannot keep its text.
  Q_PROPERTY(bool readOnly READ isReadOnly NOTIFY readOnlyChanged FINAL)
  // NOTE-20: in the state Conflict, the file that got the text.
  Q_PROPERTY(QString conflictCopy READ conflictCopy NOTIFY stateChanged FINAL)
  // Why the editor cannot keep the text of the note, or an empty text.
  Q_PROPERTY(QString notice READ notice NOTIFY readOnlyChanged FINAL)
  // D17
  Q_PROPERTY(QFont font READ font CONSTANT FINAL)

public:
  enum class State {
    // The file holds the text of the editor.
    Clean,
    Changed,
    Saving,
    // NOTE-19: the note changed outside the app, and the last save went to a
    // conflict copy.
    Conflict,
    // The last save failed.
    Error,
  };
  Q_ENUM(State)

  explicit EditorController(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);
  [[nodiscard]] QQuickItem *editor() const;
  void setEditor(QQuickItem *editor);
  [[nodiscard]] bool isActive() const;
  void setActive(bool active);
  [[nodiscard]] State state() const;
  [[nodiscard]] bool isLocked() const;
  void setLocked(bool locked);
  [[nodiscard]] bool isReadOnly() const;
  [[nodiscard]] QString conflictCopy() const;
  [[nodiscard]] QString notice() const;
  [[nodiscard]] static QFont font();

  // Saves a text that changed, now.
  Q_INVOKABLE void save();
  // EDIT-04: saves the text, and keeps the cursor and the lock of the note.
  Q_INVOKABLE void leave();
  // NOTE-20: opens the conflict copy in edit mode.
  Q_INVOKABLE void openCopy();
  // Runs `action` of the toolbar, of a menu or of a shortcut. Each change of
  // the text is one step of the undo history.
  Q_INVOKABLE void run(EditorActions::Action action);
  // Enter at the end of a list item. False when Enter is a plain new line.
  Q_INVOKABLE bool continueList();
  // The line of the text at `position`, from 0.
  Q_INVOKABLE [[nodiscard]] int lineAt(int position) const;
  // The position of the start of `line`, or of the last line.
  Q_INVOKABLE [[nodiscard]] int positionOfLine(int line) const;

Q_SIGNALS:
  void workspaceChanged();
  void configurationChanged();
  void editorChanged();
  void activeChanged();
  void stateChanged();
  void lockedChanged();
  void readOnlyChanged();
  void failed(const QString &message);

private:
  // The note in the editor, and what its file holds as far as the editor
  // knows.
  struct HeldNote {
    // Workspace::noteLoad() of the note, or -1 for none.
    int load = -1;
    QString path;
    // The read that the text of the editor starts from. Each save checks its
    // stamp.
    NoteFile file;
    // The text of that read, or of the last save that wrote the note.
    QString savedText;
  };

  void takeNote();
  void follow();
  void load(const NoteContent &note);
  void reload(const NoteContent &note);
  // Puts `text` into the document, with no undo history.
  void putText(const QString &text);
  void takeResult(const NoteEdit &edit, int load,
                  const std::expected<std::variant<NoteStamp, ConflictCopy>,
                                      QString> &result);
  void documentChanged();
  void autoSave();
  void storeState();
  void placeCursor(int position);
  [[nodiscard]] TextRange selection() const;
  [[nodiscard]] std::optional<TextChange>
  changeFor(EditorActions::Action action) const;
  // Applies `change` in one edit block, and selects its selection.
  void apply(const TextChange &change);
  [[nodiscard]] int cursorPosition() const;
  // The text of the document, with LF line endings.
  [[nodiscard]] QString text() const;
  [[nodiscard]] bool differsFrom(const QString &text) const;
  [[nodiscard]] bool keepsTheText() const;
  [[nodiscard]] State stateFor(bool changed) const;
  void setState(State state);
  void updateState();

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  QPointer<QQuickItem> m_editor;
  QPointer<QTextDocument> m_document;
  QTimer m_autoSave;
  HeldNote m_note;
  bool m_active = false;
  State m_state = State::Clean;
  bool m_locked = false;
  // False when the document cannot give back the text of the note.
  bool m_exact = true;
  bool m_failed = false;
  // The saves on their way, and the text of the last one.
  int m_saving = 0;
  QString m_sentText;
  QString m_conflictCopy;
  // A conflict copy that opens in edit mode.
  QString m_copyToOpen;
  // True while the controller puts a text into the document.
  bool m_loading = false;
};
