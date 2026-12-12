#include "sqlconnection.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include <utility>

using namespace Qt::StringLiterals;

std::expected<SqlConnection, QString> SqlConnection::open(const QString &path) {
  if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
    return std::unexpected(tr("Could not make the folder of %1")
                               .arg(QDir::toNativeSeparators(path)));
  }
  SqlConnection connection(QUuid::createUuid().toString(QUuid::WithoutBraces));
  QString error;
  {
    // removeDatabase() warns while a QSqlDatabase of the connection exists.
    QSqlDatabase database =
        QSqlDatabase::addDatabase(u"QSQLITE"_s, connection.m_name);
    database.setDatabaseName(path);
    if (!database.open()) {
      error = database.lastError().text();
    }
  }
  if (!error.isNull()) {
    return std::unexpected(
        tr("Could not open %1: %2").arg(QDir::toNativeSeparators(path), error));
  }
  return connection;
}

SqlConnection::SqlConnection(QString name) : m_name(std::move(name)) {}

SqlConnection::SqlConnection(SqlConnection &&other) noexcept
    : m_name(std::exchange(other.m_name, {})) {}

SqlConnection &SqlConnection::operator=(SqlConnection &&other) noexcept {
  std::swap(m_name, other.m_name);
  return *this;
}

SqlConnection::~SqlConnection() {
  if (!m_name.isEmpty()) {
    QSqlDatabase::removeDatabase(m_name);
  }
}

QSqlDatabase SqlConnection::database() const {
  return QSqlDatabase::database(m_name, false);
}

std::expected<QSqlQuery, QString>
SqlConnection::run(const QString &sql, const QVariantList &values) const {
  QSqlQuery query(database());
  query.setForwardOnly(true);
  if (!query.prepare(sql)) {
    return std::unexpected(query.lastError().text());
  }
  for (const QVariant &value : values) {
    const bool nullText =
        value.typeId() == QMetaType::QString && value.toString().isNull();
    query.addBindValue(nullText ? QVariant(u""_s) : value);
  }
  if (!query.exec()) {
    return std::unexpected(query.lastError().text());
  }
  return query;
}
