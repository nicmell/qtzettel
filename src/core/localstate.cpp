#include "localstate.h"

#include <QDir>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QVariant>

#include <utility>

using namespace Qt::StringLiterals;

std::expected<LocalState, QString>
LocalState::open(const AppPaths &paths, QUuid repository, Clock clock) {
  const QString path =
      paths.baseUrl().toLocalFile() + u'/' + AppPaths::state(repository);
  auto connection = SqlConnection::open(path);
  if (!connection) {
    return std::unexpected(connection.error());
  }
  for (const QString &table :
       {u"CREATE TABLE IF NOT EXISTS opens (path TEXT PRIMARY KEY, count "
        "INTEGER NOT NULL, last_open INTEGER NOT NULL)"_s,
        u"CREATE TABLE IF NOT EXISTS document_state (path TEXT PRIMARY KEY, "
        "state TEXT NOT NULL)"_s,
        // The editor states of version 1.
        u"DROP TABLE IF EXISTS editors"_s}) {
    if (const auto made = connection->run(table); !made) {
      return std::unexpected(
          tr("Could not make the tables of %1: %2")
              .arg(QDir::toNativeSeparators(path), made.error()));
    }
  }
  return LocalState(std::move(*connection), std::move(clock));
}

LocalState::LocalState(SqlConnection connection, Clock clock)
    : m_connection(std::move(connection)), m_clock(std::move(clock)) {}

std::expected<void, QString> LocalState::recordOpen(const QString &path) {
  const auto recorded = m_connection.run(
      u"INSERT INTO opens (path, count, last_open) VALUES (?, 1, ?) ON "
      "CONFLICT (path) DO UPDATE SET count = count + 1, last_open = "
      "excluded.last_open"_s,
      {path, m_clock().toMSecsSinceEpoch()});
  if (!recorded) {
    return std::unexpected(
        tr("Could not record the open of %1: %2").arg(path, recorded.error()));
  }
  return {};
}

std::expected<OpenCounts, QString> LocalState::openCounts() const {
  auto query = m_connection.run(u"SELECT path, count FROM opens"_s);
  if (!query) {
    return std::unexpected(
        tr("Could not read the open counts: %1").arg(query.error()));
  }
  OpenCounts counts;
  while (query->next()) {
    counts.insert(query->value(0).toString(), query->value(1).toInt());
  }
  return counts;
}

std::expected<QStringList, QString> LocalState::recentNotes(int count) const {
  auto query = m_connection.run(
      u"SELECT path FROM opens ORDER BY last_open DESC, path LIMIT ?"_s,
      {count});
  if (!query) {
    return std::unexpected(
        tr("Could not read the recent notes: %1").arg(query.error()));
  }
  QStringList paths;
  while (query->next()) {
    paths.append(query->value(0).toString());
  }
  return paths;
}

std::expected<std::optional<NoteOpen>, QString> LocalState::lastOpen() const {
  auto query = m_connection.run(u"SELECT path, last_open FROM opens ORDER BY "
                                "last_open DESC, path LIMIT 1"_s);
  if (!query) {
    return std::unexpected(
        tr("Could not read the last open: %1").arg(query.error()));
  }
  if (!query->next()) {
    return std::nullopt;
  }
  return NoteOpen{
      .path = query->value(0).toString(),
      .time = QDateTime::fromMSecsSinceEpoch(query->value(1).toLongLong())};
}

std::expected<QJsonObject, QString>
LocalState::documentState(const QString &path) const {
  auto query = m_connection.run(
      u"SELECT state FROM document_state WHERE path = ?"_s, {path});
  if (!query) {
    return std::unexpected(
        tr("Could not read the state of %1: %2").arg(path, query.error()));
  }
  if (!query->next()) {
    return QJsonObject();
  }
  return QJsonDocument::fromJson(query->value(0).toString().toUtf8()).object();
}

std::expected<void, QString>
LocalState::setDocumentState(const QString &path, const QJsonObject &state) {
  const auto stored = m_connection.run(
      u"INSERT INTO document_state (path, state) VALUES (?, ?) ON CONFLICT "
      "(path) DO UPDATE SET state = excluded.state"_s,
      {path,
       QString::fromUtf8(QJsonDocument(state).toJson(QJsonDocument::Compact))});
  if (!stored) {
    return std::unexpected(
        tr("Could not keep the state of %1: %2").arg(path, stored.error()));
  }
  return {};
}

std::expected<void, QString> LocalState::move(const PathChange &change) {
  // The path itself, and each path below it when it is a folder. SQLite counts
  // the characters of length() and substr() in the same way.
  for (const QString &table : {u"opens"_s, u"document_state"_s}) {
    const auto moved = m_connection.run(
        u"UPDATE OR REPLACE %1 SET path = ? || substr(path, length(?) + 1) "
        "WHERE path = ? OR substr(path, 1, length(?) + 1) = ? || '/'"_s.arg(
            table),
        {change.to, change.from, change.from, change.from, change.from});
    if (!moved) {
      return std::unexpected(tr("Could not move the state of %1 to %2: %3")
                                 .arg(change.from, change.to, moved.error()));
    }
  }
  return {};
}
