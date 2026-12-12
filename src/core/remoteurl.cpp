#include "remoteurl.h"

#include <QDir>
#include <QUrl>

#include <utility>

using namespace Qt::StringLiterals;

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
  if (!url.password().isEmpty()) {
    return std::unexpected(
        tr("The URL holds a password. Put the password or the token in its "
           "own field"));
  }
  return RemoteUrl(Kind::Http, std::move(trimmed));
}

RemoteUrl::RemoteUrl(Kind kind, QString text)
    : m_kind(kind), m_text(std::move(text)) {}

RemoteUrl::Kind RemoteUrl::kind() const { return m_kind; }

QString RemoteUrl::text() const { return m_text; }
