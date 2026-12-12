#pragma once

#include <QCoreApplication>
#include <QString>

#include <expected>

// GIT-02: the address of a Git remote.
class RemoteUrl {
  Q_DECLARE_TR_FUNCTIONS(RemoteUrl)

public:
  enum class Kind {
    // https://, or http:// to a loopback host.
    Http,
    // An absolute path or a file:// URL.
    LocalPath,
  };

  // Refuses an HTTP(S) address with a user part, so that no secret goes into
  // the configuration of Git or of the app, and plain HTTP to a host other
  // than the loopback, so that no token goes out unencrypted.
  static std::expected<RemoteUrl, QString> parse(const QString &text);

  [[nodiscard]] Kind kind() const;
  [[nodiscard]] QString text() const;

private:
  RemoteUrl(Kind kind, QString text);

  Kind m_kind;
  QString m_text;
};
