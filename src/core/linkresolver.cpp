#include "linkresolver.h"

#include "filenames.h"
#include "fileoperations.h"
#include "htmlentities.h"
#include "textkey.h"

#include <QDir>
#include <QUrl>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// `path` without the extension of its file name.
QString withoutExtension(const QString &path) {
  return pathIn(parentOf(path), FileNames::stemOf(nameOf(path)).toString());
}

// `path` with no . and .. segments, or none for a path above the root.
std::optional<QString> cleanedPath(const QString &path) {
  const QString cleaned = QDir::cleanPath(path);
  if (cleaned == u".." || cleaned.startsWith(u"../") ||
      cleaned.startsWith(u'/')) {
    return std::nullopt;
  }
  return cleaned == u"." ? QString() : cleaned;
}

// LINK-02: the path of `target`, from the root for a leading /, else from
// `folder`.
std::optional<QString> pathOf(const QString &target, const QString &folder) {
  if (target.startsWith(u'/')) {
    return cleanedPath(target.sliced(1));
  }
  return cleanedPath(folder.isEmpty() ? target : folder + u'/' + target);
}

// Q-05: the candidate in `folder`, else the one with the fewest folders, else
// the first by path.
std::optional<QString> nearest(QStringList candidates, const QString &folder) {
  std::ranges::sort(candidates);
  if (candidates.isEmpty()) {
    return std::nullopt;
  }
  const QString folderKey = comparisonKey(folder);
  const auto inFolder =
      std::ranges::find_if(candidates, [&folderKey](const QString &path) {
        return comparisonKey(parentOf(path)) == folderKey;
      });
  if (inFolder != candidates.end()) {
    return *inFolder;
  }
  return *std::ranges::min_element(
      candidates, {}, [](const QString &path) { return path.count(u'/'); });
}

} // namespace

LinkResolver::LinkResolver(const QList<LinkableDocument> &documents) {
  // The first document of a path or an ID in the order of the paths wins.
  QList<LinkableDocument> sorted = documents;
  std::ranges::sort(sorted, {}, &LinkableDocument::path);
  for (const LinkableDocument &document : std::as_const(sorted)) {
    m_byPath.tryEmplace(comparisonKey(document.path), document.path);
    const QString name = nameOf(document.path);
    m_byName.insert(comparisonKey(name), document.path);
    // LST-05
    if (document.isNote) {
      m_byPath.tryEmplace(comparisonKey(withoutExtension(document.path)),
                          document.path);
      if (const QStringView stem = FileNames::stemOf(name); stem != name) {
        m_byName.insert(comparisonKey(stem), document.path);
      }
    }
    if (!document.noteId.isEmpty()) {
      m_byId.tryEmplace(comparisonKey(document.noteId), document.path);
    }
    // LINK-05: each folder that holds the document, up to the root.
    for (QString folder = parentOf(document.path);; folder = parentOf(folder)) {
      m_folders.insert(comparisonKey(folder), folder);
      if (folder.isEmpty()) {
        break;
      }
    }
  }
}

ResolvedLink LinkResolver::resolve(const LinkTarget &link) const {
  const QString raw = link.target.trimmed();
  if (hasUriScheme(raw)) {
    return {.kind = LinkKind::Outside, .path = raw, .fragment = {}};
  }
  // LINK-09
  const QString decoded =
      decodeEntities(QUrl::fromPercentEncoding(raw.toUtf8()));
  const QString folder = parentOf(link.notePath);
  // A file name can hold a #, so the whole target comes first.
  if (const std::optional<QString> note = noteFor(decoded, folder)) {
    return {.kind = LinkKind::Note, .path = *note, .fragment = {}};
  }
  const qsizetype hash = decoded.indexOf(u'#');
  if (hash < 0) {
    const std::optional<QString> known = folderFor(decoded, folder);
    return {.kind = known ? LinkKind::Folder : LinkKind::Invalid,
            .path = known.value_or(QString()),
            .fragment = {}};
  }
  // LINK-06: a heading of a note, or of the note of the link for an empty
  // target.
  const QString target = decoded.first(hash);
  const QString heading = decoded.sliced(hash + 1);
  const std::optional<QString> note =
      target.isEmpty() ? std::optional<QString>(link.notePath)
                       : noteFor(target, folder);
  if (!note || (target.isEmpty() && heading.isEmpty())) {
    return {.kind = LinkKind::Invalid, .path = {}, .fragment = heading};
  }
  return {.kind = LinkKind::Note, .path = *note, .fragment = heading};
}

std::optional<QString> LinkResolver::folderFor(const QString &target,
                                               const QString &folder) const {
  if (!target.endsWith(u'/')) {
    return std::nullopt;
  }
  const std::optional<QString> path = pathOf(target, folder);
  if (!path) {
    return std::nullopt;
  }
  const auto known = m_folders.constFind(comparisonKey(*path));
  return known == m_folders.cend() ? std::nullopt
                                   : std::optional<QString>(*known);
}

std::optional<QString> LinkResolver::noteFor(const QString &target,
                                             const QString &folder) const {
  // LINK-03
  if (const auto byId = m_byId.constFind(comparisonKey(target));
      byId != m_byId.cend()) {
    return *byId;
  }
  if (target.endsWith(u'/')) {
    return std::nullopt;
  }
  if (target.contains(u'/') || target == u"..") {
    const std::optional<QString> path = pathOf(target, folder);
    if (!path) {
      return std::nullopt;
    }
    const auto byPath = m_byPath.constFind(comparisonKey(*path));
    return byPath == m_byPath.cend() ? std::nullopt
                                     : std::optional<QString>(*byPath);
  }
  // LINK-01
  return nearest(m_byName.values(comparisonKey(target)), folder);
}

std::optional<NoteHeading> findHeading(const QList<NoteHeading> &headings,
                                       QStringView reference) {
  const QString key = comparisonKey(reference.trimmed());
  if (key.isEmpty()) {
    return std::nullopt;
  }
  const auto found =
      std::ranges::find_if(headings, [&key](const NoteHeading &heading) {
        return comparisonKey(heading.text) == key ||
               comparisonKey(heading.slug) == key;
      });
  if (found == headings.end()) {
    return std::nullopt;
  }
  return *found;
}

bool hasUriScheme(QStringView target) {
  const auto isAsciiLetter = [](QChar character) {
    return (character >= u'a' && character <= u'z') ||
           (character >= u'A' && character <= u'Z');
  };
  if (target.isEmpty() || !isAsciiLetter(target.front())) {
    return false;
  }
  // RFC 3986: a letter, then letters, digits, +, - and ., then a colon.
  for (const QChar character : target.sliced(1)) {
    if (character == u':') {
      return true;
    }
    const bool schemeCharacter =
        isAsciiLetter(character) || (character >= u'0' && character <= u'9') ||
        character == u'+' || character == u'-' || character == u'.';
    if (!schemeCharacter) {
      return false;
    }
  }
  return false;
}
