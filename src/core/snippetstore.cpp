#include "snippetstore.h"

#include "fileoperations.h"

#include <StorageKit/Dir.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QUuid>

using namespace Qt::StringLiterals;

std::expected<QList<Snippet>, QString>
SnippetStore::load(const AppPaths &paths) {
  const StorageKit::Dir data(paths.baseUrl());
  if (!data.exists(AppPaths::snippets())) {
    return QList<Snippet>{
        {.name = u"date"_s, .expansion = u"$$yyyy-MM-dd$$"_s}};
  }
  const auto bytes = readFile(data, AppPaths::snippets());
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  QJsonParseError parseError{};
  const QJsonDocument document = QJsonDocument::fromJson(*bytes, &parseError);
  if (parseError.error != QJsonParseError::NoError) {
    return std::unexpected(
        tr("%1 is not valid JSON: %2")
            .arg(AppPaths::snippets(), parseError.errorString()));
  }
  const QJsonValue list = document.object().value(u"snippets"_s);
  if (!document.isObject() || !list.isArray()) {
    return std::unexpected(
        tr("%1 holds no list of snippets").arg(AppPaths::snippets()));
  }
  QList<Snippet> snippets;
  const QJsonArray items = list.toArray();
  snippets.reserve(items.size());
  for (const QJsonValueConstRef item : items) {
    const QJsonObject object = item.toObject();
    snippets.append({.name = object.value(u"name"_s).toString(),
                     .expansion = object.value(u"expansion"_s).toString()});
  }
  return snippets;
}

std::expected<void, QString>
SnippetStore::save(const AppPaths &paths, const QList<Snippet> &snippets) {
  QJsonArray items;
  for (const Snippet &snippet : snippets) {
    items.append(QJsonObject{{u"name"_s, snippet.name},
                             {u"expansion"_s, snippet.expansion}});
  }
  StorageKit::Dir data(paths.baseUrl());
  const auto written =
      safeWrite(data, AppPaths::snippets(),
                QJsonDocument(QJsonObject{{u"snippets"_s, items}}).toJson());
  if (!written) {
    return std::unexpected(written.error());
  }
  return {};
}

QString SnippetStore::expand(QStringView expansion, const QDateTime &now) {
  static const QRegularExpression datePattern(u"\\$\\$(.+?)\\$\\$"_s);
  QString text;
  qsizetype copied = 0;
  for (const QRegularExpressionMatch &match :
       datePattern.globalMatchView(expansion)) {
    text += expansion.sliced(copied, match.capturedStart() - copied);
    text += now.toString(match.capturedView(1));
    copied = match.capturedEnd();
  }
  text += expansion.sliced(copied);
  constexpr QStringView uuid = u"$uuid$";
  for (qsizetype found = text.indexOf(uuid); found >= 0;
       found = text.indexOf(uuid, found)) {
    text.replace(found, uuid.size(),
                 QUuid::createUuid().toString(QUuid::WithoutBraces));
  }
  return text;
}
