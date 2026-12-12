#pragma once

#include "apppaths.h"
#include "clock.h"
#include "sqlconnection.h"

#include <QCoreApplication>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <expected>

// NOTE-12: the count of opens of each note, by its path.
using OpenCounts = QHash<QString, int>;

// A note or a folder that moves to another path.
struct PathChange {
  QString from;
  QString to;
};

// The data of a repository that stays on this device, in AppPaths::state() of
// the data folder: the opens of each note.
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
  // The caller of a rename or a move of a note or a folder tells the state.
  std::expected<void, QString> move(const PathChange &change);

private:
  LocalState(SqlConnection connection, Clock clock);

  SqlConnection m_connection;
  Clock m_clock;
};
