#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QFileDevice>
#include <QIODevice>
#include <QString>
#include <QTime>
#include <QtClassHelperMacros>

#include <csignal>
#include <expected>
#include <sys/resource.h>
#include <tuple>

inline QString messageOf(const QString &error) { return error; }
// The message of an error type with a `message` field.
template <typename Error> QString messageOf(const Error &error) {
  return error.message;
}

// The text of the error of `result`, or an empty text.
template <typename T, typename Error>
QByteArray errorOf(const std::expected<T, Error> &result) {
  return result ? QByteArray() : messageOf(result.error()).toUtf8();
}

// A Thursday.
inline QDateTime thursdayMorning() { return {QDate(2026, 3, 5), QTime(9, 15)}; }

inline bool writeFile(const QString &path, QByteArrayView bytes) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) &&
         file.write(bytes.data(), bytes.size()) == bytes.size();
}

// The bytes of the file at `path`, or no bytes when it cannot be read.
inline QByteArray contentOf(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Other permissions for the file or the folder at `path`, until the end of the
// scope.
class PermissionChange {
public:
  PermissionChange(const QString &path, QFileDevice::Permissions permissions)
      : m_path(path), m_previous(QFile::permissions(path)),
        m_set(QFile::setPermissions(path, permissions)) {}
  ~PermissionChange() { QFile::setPermissions(m_path, m_previous); }
  Q_DISABLE_COPY_MOVE(PermissionChange)

  [[nodiscard]] bool isSet() const { return m_set; }

private:
  QString m_path;
  QFileDevice::Permissions m_previous;
  bool m_set;
};

// Writes past `bytes` fail in this process, as on a full disk.
class FileSizeLimit {
public:
  explicit FileSizeLimit(rlim_t bytes)
      : m_signalHandler(std::signal(SIGXFSZ, SIG_IGN)), m_set(limit(bytes)) {}
  ~FileSizeLimit() {
    if (m_set) {
      ::setrlimit(RLIMIT_FSIZE, &m_previous);
    }
    std::ignore = std::signal(SIGXFSZ, m_signalHandler);
  }
  Q_DISABLE_COPY_MOVE(FileSizeLimit)

  [[nodiscard]] bool isSet() const { return m_set; }

private:
  bool limit(rlim_t bytes) {
    if (::getrlimit(RLIMIT_FSIZE, &m_previous) != 0) {
      return false;
    }
    rlimit limited = m_previous;
    limited.rlim_cur = bytes;
    return ::setrlimit(RLIMIT_FSIZE, &limited) == 0;
  }

  rlimit m_previous{};
  void (*m_signalHandler)(int);
  bool m_set;
};
