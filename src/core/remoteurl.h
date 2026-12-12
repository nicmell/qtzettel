#pragma once

#include <QCoreApplication>
#include <QString>

#include <expected>

// GIT-02: the address of a Git remote.
class RemoteUrl {
  Q_DECLARE_TR_FUNCTIONS(RemoteUrl)

public:
  enum class Kind {
    // http:// or https://
    Http,
    // An absolute path or a file:// URL.
    LocalPath,
  };

  // Refuses an address that holds a password, so that no secret goes into
  // the configuration of Git or of the app.
  static std::expected<RemoteUrl, QString> parse(const QString &text);

  [[nodiscard]] Kind kind() const;
  [[nodiscard]] QString text() const;

private:
  RemoteUrl(Kind kind, QString text);

  Kind m_kind;
  QString m_text;
};
