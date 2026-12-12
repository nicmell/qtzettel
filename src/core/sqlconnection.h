#pragma once

#include <QCoreApplication>
#include <QString>
#include <QVariant>
#include <QtClassHelperMacros>

#include <expected>

class QSqlDatabase;
class QSqlQuery;

// A connection of Qt Sql to one SQLite file, with a name of its own. Only the
// thread that opens it uses it.
class SqlConnection {
  Q_DECLARE_TR_FUNCTIONS(SqlConnection)

public:
  // Makes the file and its folder when they are missing.
  static std::expected<SqlConnection, QString> open(const QString &path);

  SqlConnection(SqlConnection &&other) noexcept;
  SqlConnection &operator=(SqlConnection &&other) noexcept;
  ~SqlConnection();
  Q_DISABLE_COPY(SqlConnection)

  [[nodiscard]] QSqlDatabase database() const;
  // Runs `sql` with `values` bound to its placeholders in order. A null QString
  // binds as an empty text, not as NULL. The error is the text of the driver.
  [[nodiscard]] std::expected<QSqlQuery, QString>
  run(const QString &sql, const QVariantList &values = {}) const;

private:
  explicit SqlConnection(QString name);

  QString m_name;
};
