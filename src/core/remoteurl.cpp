#include "remoteurl.h"

#include <QDir>
#include <QHostAddress>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QUrl>

#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr int sshPort = 22;

bool isLoopback(const QString &host) {
  return host == u"localhost"_s || QHostAddress(host).isLoopback();
}

} // namespace

std::expected<RemoteUrl, QString> RemoteUrl::parse(const QString &text) {
  QString trimmed = text.trimmed();
  if (trimmed.isEmpty()) {
    return std::unexpected(tr("A remote needs a URL"));
  }
  if (QDir::isAbsolutePath(trimmed)) {
    return RemoteUrl(Kind::LocalPath, std::move(trimmed));
  }
  if (!trimmed.contains(u"://"_s)) {
    static const QRegularExpression scpLike(
        u"^[^@/:\\s]+@([^@/:\\s]+):\\S+$"_s);
    const QRegularExpressionMatch match = scpLike.match(trimmed);
    if (match.hasMatch()) {
      QString host = match.captured(1);
      return RemoteUrl(Kind::Ssh, std::move(trimmed), std::move(host));
    }
  }
  return parseUrl(std::move(trimmed));
}

std::expected<RemoteUrl, QString> RemoteUrl::parseUrl(QString text) {
  const QUrl url(text, QUrl::StrictMode);
  const QString scheme = url.scheme().toLower();
  if (url.isValid() && scheme == u"file"_s) {
    return RemoteUrl(Kind::LocalPath, std::move(text));
  }
  if (url.isValid() && scheme == u"ssh"_s) {
    return parseSshUrl(url, std::move(text));
  }
  if (!url.isValid() || (scheme != u"https"_s && scheme != u"http"_s) ||
      url.host().isEmpty()) {
    return std::unexpected(tr("\"%1\" is no HTTPS or SSH URL, such as "
                              "https://host/notes.git or git@host:notes.git")
                               .arg(text));
  }
  // A token pasted as the user part would go into the Git configuration.
  if (!url.userInfo().isEmpty()) {
    return std::unexpected(
        tr("The URL holds a user part. Put the user name, the password or "
           "the token in their own fields"));
  }
  if (scheme == u"http"_s && !isLoopback(url.host())) {
    return std::unexpected(
        tr("Plain HTTP would send the token unencrypted. Use an https:// URL"));
  }
  return RemoteUrl(Kind::Http, std::move(text));
}

std::expected<RemoteUrl, QString> RemoteUrl::parseSshUrl(const QUrl &url,
                                                         QString text) {
  if (url.userName().isEmpty() || url.host().isEmpty()) {
    return std::unexpected(
        tr("An SSH URL needs a user and a host, such as git@host:notes.git"));
  }
  // A password would go into the Git configuration.
  if (!url.password().isEmpty()) {
    return std::unexpected(
        tr("The URL holds a password. SSH takes a key in its own field"));
  }
  const int port = url.port(sshPort);
  QString knownHost = port == sshPort
                          ? url.host()
                          : u"[%1]:%2"_s.arg(url.host(), QString::number(port));
  return RemoteUrl(Kind::Ssh, std::move(text), std::move(knownHost));
}

RemoteUrl::RemoteUrl(Kind kind, QString text, QString knownHost)
    : m_kind(kind), m_text(std::move(text)), m_knownHost(std::move(knownHost)) {
}

RemoteUrl::Kind RemoteUrl::kind() const { return m_kind; }

QString RemoteUrl::text() const { return m_text; }

QString RemoteUrl::knownHost() const { return m_knownHost; }
