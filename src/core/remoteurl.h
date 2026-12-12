#pragma once

#include <QCoreApplication>
#include <QString>
#include <QUrl>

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
    // ssh://user@host/path, or user@host:path as scp writes it.
    Ssh,
  };

  // Refuses an SSH address with no user or with a password, and an HTTP(S)
  // address with a user part, so that no secret goes into
  // the configuration of Git or of the app, and plain HTTP to a host other
  // than the loopback, so that no token goes out unencrypted.
  static std::expected<RemoteUrl, QString> parse(const QString &text);

  [[nodiscard]] Kind kind() const;
  [[nodiscard]] QString text() const;
  // D20: for an SSH address, the host as the known hosts name it: the host,
  // or [host]:port for a port other than 22.
  [[nodiscard]] QString knownHost() const;

private:
  RemoteUrl(Kind kind, QString text, QString knownHost = {});

  // An address with a scheme.
  static std::expected<RemoteUrl, QString> parseUrl(QString text);
  // An address with the scheme ssh.
  static std::expected<RemoteUrl, QString> parseSshUrl(const QUrl &url,
                                                       QString text);

  Kind m_kind;
  QString m_text;
  QString m_knownHost;
};
