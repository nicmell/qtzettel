#pragma once

#include "apppaths.h"
#include "clock.h"
#include "sqlconnection.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <expected>
#include <optional>

// NOTE-12: the count of opens of each note, by its path.
using OpenCounts = QHash<QString, int>;

// A note or a folder that moves to another path.
struct PathChange {
  QString from;
  QString to;
};

// A note, and the time of its last open.
struct NoteOpen {
  QString path;
  QDateTime time;
};

// EDIT-02: what edit mode keeps of a note between two opens.
struct EditorState {
  // The position of the cursor in the text, in UTF-16 units.
  int cursor = 0;
  bool locked = false;
};

// The data of a repository that stays on this device, in AppPaths::state() of
// the data folder: the opens of each note, and the state of edit mode.
class LocalState {
  Q_DECLARE_TR_FUNCTIONS(LocalState)

public:
  // Makes the file when it is missing. The state works on the thread that
  // opens it. `clock` gives the time of each open.
  static std::expected<LocalState, QString> open(const AppPaths &paths,
                                                 QUuid repository, Clock clock);

  std::expected<void, QString> recordOpen(const QString &path);
  [[nodiscard]] std::expected<OpenCounts, QString> openCounts() const;
  // REPO-06: at most `count` notes, the note opened last first.
  [[nodiscard]] std::expected<QStringList, QString>
  recentNotes(int count) const;
  // REPO-06: none when no note was opened.
  [[nodiscard]] std::expected<std::optional<NoteOpen>, QString>
  lastOpen() const;
  // The default state for a note that edit mode never left.
  [[nodiscard]] std::expected<EditorState, QString>
  editorState(const QString &path) const;
  std::expected<void, QString> setEditorState(const QString &path,
                                              EditorState state);
  // The caller of a rename or a move of a note or a folder tells the state.
  std::expected<void, QString> move(const PathChange &change);

private:
  LocalState(SqlConnection connection, Clock clock);

  SqlConnection m_connection;
  Clock m_clock;
};
