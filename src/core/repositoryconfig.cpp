#include "repositoryconfig.h"

#include "fileoperations.h"
#include "textkey.h"

#include <StorageKit/Dir.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QRegularExpressionMatch>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr QStringView configFolder = u".qtzettel";
constexpr QStringView configPath = u".qtzettel/config.json";
constexpr QStringView uidRegexKey = u"uid_regex";
constexpr QStringView mountKey = u"mount";
constexpr QStringView excludedPathsKey = u"excluded_paths";
constexpr QStringView excludedTagsKey = u"excluded_tags";

// The texts of a JSON array. A value of another type gives no text.
QStringList textsOf(const QJsonValue &value) {
  QStringList texts;
  const QJsonArray array = value.toArray();
  for (const auto item : array) {
    if (item.isString()) {
      texts.append(item.toString());
    }
  }
  return texts;
}

// The regular expression of a pattern of excluded_paths, with or without its
// first /. A pattern that ends with / matches a folder and all its content.
QRegularExpression pathRegex(QStringView pattern) {
  QString glob = pattern.toString().normalized(QString::NormalizationForm_C);
  if (!glob.startsWith(u'/')) {
    glob.prepend(u'/');
  }
  const bool folder = glob.endsWith(u'/');
  if (folder) {
    glob.chop(1);
  }
  // In the wildcard syntax, [[] is a literal [.
  glob.replace(u'[', u"[[]"_s);
  QString regex = QRegularExpression::wildcardToRegularExpression(
      glob, QRegularExpression::NonPathWildcardConversion |
                QRegularExpression::UnanchoredWildcardConversion);
  if (folder) {
    regex += u"(/.*)?"_s;
  }
  return QRegularExpression(QRegularExpression::anchoredPattern(regex),
                            QRegularExpression::CaseInsensitiveOption |
                                QRegularExpression::DotMatchesEverythingOption);
}

QList<QRegularExpression> pathRegexes(const QStringList &patterns) {
  QList<QRegularExpression> regexes;
  regexes.reserve(patterns.size());
  for (const QString &pattern : patterns) {
    if (pattern.isEmpty()) {
      continue;
    }
    // A pattern with half of a surrogate pair does not compile, and each
    // match of it warns.
    if (QRegularExpression regex = pathRegex(pattern); regex.isValid()) {
      regexes.append(std::move(regex));
    }
  }
  return regexes;
}

QSet<QString> keysOf(const QStringList &texts) {
  QSet<QString> keys;
  keys.reserve(texts.size());
  for (const QString &text : texts) {
    keys.insert(comparisonKey(text));
  }
  return keys;
}

QRegularExpression uidRegexOf(const QString &pattern) {
  return QRegularExpression(pattern,
                            QRegularExpression::UseUnicodePropertiesOption);
}

// The object in the configuration file of the repository at `root`. Empty with
// no file, and with a file of white space.
std::expected<QJsonObject, QString> readObject(const QUrl &root) {
  const StorageKit::Dir dir(root);
  if (!dir.exists()) {
    return std::unexpected(
        RepositoryConfig::tr("The repository folder %1 does not exist")
            .arg(root.toDisplayString()));
  }
  if (!dir.exists(configPath.toString())) {
    return QJsonObject();
  }
  const auto bytes = readFile(dir, configPath.toString());
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  if (bytes->trimmed().isEmpty()) {
    return QJsonObject();
  }
  const QJsonDocument document = QJsonDocument::fromJson(*bytes);
  if (!document.isObject()) {
    return std::unexpected(
        RepositoryConfig::tr("%1 does not hold a JSON object").arg(configPath));
  }
  return document.object();
}

} // namespace

RepositoryConfig::RepositoryConfig(const QJsonObject &object)
    : m_mount(object.value(mountKey).toString()),
      m_uidRegex(uidRegexOf(object.value(uidRegexKey).toString())),
      m_excludedPaths(textsOf(object.value(excludedPathsKey))),
      m_pathPatterns(pathRegexes(m_excludedPaths)),
      m_excludedTags(textsOf(object.value(excludedTagsKey))),
      m_excludedTagKeys(keysOf(m_excludedTags)) {}

QString RepositoryConfig::filePath() { return configPath.toString(); }

std::expected<RepositoryConfig, QString>
RepositoryConfig::load(const QUrl &root) {
  const auto object = readObject(root);
  if (!object) {
    return std::unexpected(object.error());
  }
  return RepositoryConfig(*object);
}

std::expected<void, QString> RepositoryConfig::save(const QUrl &root) {
  auto object = readObject(root);
  if (!object) {
    return std::unexpected(object.error());
  }
  for (const auto [key, value] : std::as_const(m_changes).asKeyValueRange()) {
    object->insert(key.toString(), value);
  }
  StorageKit::Dir dir(root);
  if (const auto made = makeFolders(dir, configFolder.toString()); !made) {
    return std::unexpected(made.error());
  }
  if (const auto written = safeWrite(dir, configPath.toString(),
                                     QJsonDocument(*object).toJson());
      !written) {
    return std::unexpected(written.error());
  }
  *this = RepositoryConfig(*object);
  return {};
}

QString RepositoryConfig::uidRegex() const { return m_uidRegex.pattern(); }

void RepositoryConfig::setUidRegex(const QString &pattern) {
  m_uidRegex = uidRegexOf(pattern);
  m_changes.insert(uidRegexKey, pattern);
}

QString RepositoryConfig::mount() const { return m_mount; }

void RepositoryConfig::setMount(const QString &mount) {
  m_mount = mount;
  m_changes.insert(mountKey, mount);
}

QStringList RepositoryConfig::excludedPaths() const { return m_excludedPaths; }

void RepositoryConfig::setExcludedPaths(const QStringList &patterns) {
  m_excludedPaths = patterns;
  m_pathPatterns = pathRegexes(patterns);
  m_changes.insert(excludedPathsKey, QJsonArray::fromStringList(patterns));
}

QStringList RepositoryConfig::excludedTags() const { return m_excludedTags; }

void RepositoryConfig::setExcludedTags(const QStringList &tags) {
  m_excludedTags = tags;
  m_excludedTagKeys = keysOf(tags);
  m_changes.insert(excludedTagsKey, QJsonArray::fromStringList(tags));
}

bool RepositoryConfig::isExcluded(QStringView path) const {
  QString rooted =
      (u'/' + path.toString()).normalized(QString::NormalizationForm_C);
  while (rooted.size() > 1) {
    if (std::ranges::any_of(m_pathPatterns,
                            [&rooted](const QRegularExpression &pattern) {
                              return pattern.match(rooted).hasMatch();
                            })) {
      return true;
    }
    rooted.truncate(std::max<qsizetype>(rooted.lastIndexOf(u'/'), 1));
  }
  return false;
}

bool RepositoryConfig::isExcludedTag(QStringView tag) const {
  return m_excludedTagKeys.contains(comparisonKey(tag));
}

QString RepositoryConfig::noteId(QStringView fileName) const {
  if (!m_uidRegex.isValid()) {
    return {};
  }
  return m_uidRegex.matchView(fileName).captured(0);
}
