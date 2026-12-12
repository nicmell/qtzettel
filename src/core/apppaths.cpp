#include "apppaths.h"

using namespace Qt::StringLiterals;

namespace {

QString idText(QUuid id) { return id.toString(QUuid::WithoutBraces); }

} // namespace

AppPaths::AppPaths(const QString &base)
    : m_baseUrl(QUrl::fromLocalFile(base)) {}

QUrl AppPaths::baseUrl() const { return m_baseUrl; }

QString AppPaths::repository(QUuid id) {
  return u"repositories/"_s + idText(id);
}

QString AppPaths::repositoryList() { return u"repositories.json"_s; }

QString AppPaths::index(QUuid repository) {
  return u"index/"_s + idText(repository) + u".sqlite"_s;
}

QString AppPaths::state(QUuid repository) {
  return u"state/"_s + idText(repository) + u".sqlite"_s;
}

QString AppPaths::trash(QUuid repository) {
  return u"trash/"_s + idText(repository);
}

QString AppPaths::keys() { return u"keys.json"_s; }

QString AppPaths::snippets() { return u"snippets.json"_s; }

QString AppPaths::knownHosts() { return u".ssh/known_hosts"_s; }

QString AppPaths::log(QUuid repository) {
  return u"logs/"_s + idText(repository) + u".log"_s;
}

QString AppPaths::oldLog(QUuid repository) {
  return u"logs/"_s + idText(repository) + u".1.log"_s;
}
