#include "repositoryconfig.h"

#include "fileoperations.h"

#include <StorageKit/Dir.h>

#include <QRegularExpressionMatch>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr QStringView configFolder = u".qtzettel";
constexpr QStringView configPath = u".qtzettel/config";
constexpr QStringView uidRegexKey = u"uid_regex";
constexpr QStringView mountKey = u"mount";
constexpr QStringView excludedPathsKey = u"excluded_paths";
constexpr QStringView excludedTagsKey = u"excluded_tags";

// The key of a `key = value` line, or empty.
QStringView keyOf(QStringView line) {
  const qsizetype equals = line.indexOf(u'=');
  return equals < 0 ? QStringView() : line.first(equals).trimmed();
}

QString valueOf(QStringView line) {
  return line.sliced(line.indexOf(u'=') + 1).trimmed().toString();
}

QString unquoted(QStringView item) {
  if (item.size() >= 2 && item.startsWith(u'"') && item.endsWith(u'"')) {
    return item.sliced(1, item.size() - 2).toString();
  }
  return item.toString();
}

// The items of a comma-separated list. A comma between double quotes belongs
// to its item.
QStringList listItems(QStringView value) {
  QStringList items;
  items.reserve(value.count(u',') + 1);
  bool quoted = false;
  qsizetype start = 0;
  for (qsizetype index = 0; index <= value.size(); ++index) {
    const bool end = index == value.size();
    if (!end && value.at(index) == u'"') {
      quoted = !quoted;
    }
    if (end || (value.at(index) == u',' && !quoted)) {
      const QStringView item = value.sliced(start, index - start).trimmed();
      if (!item.isEmpty()) {
        items.append(unquoted(item));
      }
      start = index + 1;
    }
  }
  return items;
}

QString listValue(const QStringList &items) {
  QStringList parts;
  parts.reserve(items.size());
  for (const QString &item : items) {
    const bool quote = item.contains(u',') || item != item.trimmed();
    parts.append(quote ? u'"' + item + u'"' : item);
  }
  return parts.join(u',');
}

// The regular expression of a pattern of excluded_paths, with or without its
// first /. A pattern that ends with / matches a folder and all its content. *
// matches any run of characters, / too, and ? matches one character. Letter
// case does not count.
QRegularExpression pathRegex(QStringView pattern) {
  QString glob = pattern.toString().normalized(QString::NormalizationForm_C);
  if (!glob.startsWith(u'/')) {
    glob.prepend(u'/');
  }
  const bool folder = glob.endsWith(u'/');
  if (folder) {
    glob.chop(1);
  }
  QString regex;
  for (const QChar unit : std::as_const(glob)) {
    const char16_t character = unit.unicode();
    if (character == u'*') {
      regex += u".*"_s;
    } else if (character == u'?') {
      regex += u'.';
    } else {
      regex += QRegularExpression::escape(QString(character));
    }
  }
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
    regexes.append(pathRegex(pattern));
  }
  return regexes;
}

void putLine(QStringList &lines, QStringView key, const QString &value) {
  const QString line = key + u" = "_s + value;
  for (qsizetype index = lines.size() - 1; index >= 0; --index) {
    if (keyOf(lines.at(index)) == key) {
      lines[index] = line;
      return;
    }
  }
  lines.append(line);
}

QString textOf(const QStringList &lines) {
  return lines.isEmpty() ? QString() : lines.join(u'\n') + u'\n';
}

QRegularExpression uidRegexOf(const QString &pattern) {
  return QRegularExpression(pattern,
                            QRegularExpression::UseUnicodePropertiesOption);
}

} // namespace

std::expected<RepositoryConfig, QString>
RepositoryConfig::load(const QUrl &root) {
  const StorageKit::Dir dir(root);
  if (!dir.exists()) {
    return std::unexpected(tr("The repository folder %1 does not exist")
                               .arg(root.toDisplayString()));
  }
  if (!dir.exists(configPath.toString())) {
    return RepositoryConfig();
  }
  const auto bytes = readFile(dir, configPath.toString());
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  return parse(QString::fromUtf8(*bytes));
}

RepositoryConfig RepositoryConfig::parse(QStringView text) {
  RepositoryConfig config;
  config.m_lines = text.toString().split(u'\n');
  if (config.m_lines.constLast().isEmpty()) {
    config.m_lines.removeLast();
  }
  for (const QString &line : std::as_const(config.m_lines)) {
    const QStringView key = keyOf(line);
    if (key == uidRegexKey) {
      config.m_uidRegex = uidRegexOf(valueOf(line));
    } else if (key == mountKey) {
      config.m_mount = valueOf(line);
    } else if (key == excludedPathsKey) {
      config.m_excludedPaths = listItems(valueOf(line));
      config.m_pathPatterns = pathRegexes(config.m_excludedPaths);
    } else if (key == excludedTagsKey) {
      config.m_excludedTags = listItems(valueOf(line));
    }
  }
  return config;
}

std::expected<void, QString> RepositoryConfig::save(const QUrl &root) {
  const auto current = load(root);
  if (!current) {
    return std::unexpected(current.error());
  }
  QStringList lines = current->m_lines;
  for (const auto [key, value] : std::as_const(m_changes).asKeyValueRange()) {
    putLine(lines, key, value);
  }
  const QString merged = textOf(lines);
  StorageKit::Dir dir(root);
  if (const auto made = makeFolders(dir, configFolder.toString()); !made) {
    return std::unexpected(made.error());
  }
  if (const auto written =
          safeWrite(dir, configPath.toString(), merged.toUtf8());
      !written) {
    return std::unexpected(written.error());
  }
  *this = parse(merged);
  return {};
}

QString RepositoryConfig::text() const { return textOf(m_lines); }

QString RepositoryConfig::uidRegex() const { return m_uidRegex.pattern(); }

void RepositoryConfig::setUidRegex(const QString &pattern) {
  m_uidRegex = uidRegexOf(pattern);
  setLine(uidRegexKey, pattern);
}

QString RepositoryConfig::mount() const { return m_mount; }

void RepositoryConfig::setMount(const QString &mount) {
  m_mount = mount;
  setLine(mountKey, mount);
}

QStringList RepositoryConfig::excludedPaths() const { return m_excludedPaths; }

void RepositoryConfig::setExcludedPaths(const QStringList &patterns) {
  m_excludedPaths = patterns;
  m_pathPatterns = pathRegexes(patterns);
  setLine(excludedPathsKey, listValue(patterns));
}

QStringList RepositoryConfig::excludedTags() const { return m_excludedTags; }

void RepositoryConfig::setExcludedTags(const QStringList &tags) {
  m_excludedTags = tags;
  setLine(excludedTagsKey, listValue(tags));
}

bool RepositoryConfig::isExcluded(QStringView path) const {
  const QString rooted =
      (u'/' + path.toString()).normalized(QString::NormalizationForm_C);
  return std::ranges::any_of(m_pathPatterns,
                             [&rooted](const QRegularExpression &pattern) {
                               return pattern.match(rooted).hasMatch();
                             });
}

bool RepositoryConfig::isExcludedTag(QStringView tag) const {
  return std::ranges::any_of(m_excludedTags, [tag](const QString &excluded) {
    return tag.compare(excluded, Qt::CaseInsensitive) == 0;
  });
}

QString RepositoryConfig::noteId(QStringView fileName) const {
  if (!m_uidRegex.isValid()) {
    return {};
  }
  return m_uidRegex.matchView(fileName).captured(0);
}

void RepositoryConfig::setLine(QStringView key, const QString &value) {
  putLine(m_lines, key, value);
  m_changes.insert(key.toString(), value);
}
