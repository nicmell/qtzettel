#include "remoteurl.h"

#include <QDir>
#include <QHostAddress>
#include <QUrl>

#include <utility>

using namespace Qt::StringLiterals;

namespace {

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
  const QUrl url(trimmed, QUrl::StrictMode);
  const QString scheme = url.scheme().toLower();
  if (url.isValid() && scheme == u"file"_s) {
    return RemoteUrl(Kind::LocalPath, std::move(trimmed));
  }
  if (!url.isValid() || (scheme != u"https"_s && scheme != u"http"_s) ||
      url.host().isEmpty()) {
    return std::unexpected(
        tr("\"%1\" is no HTTPS URL, such as https://host/notes.git")
            .arg(trimmed));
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
  return RemoteUrl(Kind::Http, std::move(trimmed));
}

RemoteUrl::RemoteUrl(Kind kind, QString text)
    : m_kind(kind), m_text(std::move(text)) {}

RemoteUrl::Kind RemoteUrl::kind() const { return m_kind; }

QString RemoteUrl::text() const { return m_text; }
