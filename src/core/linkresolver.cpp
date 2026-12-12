#include "linkresolver.h"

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
  const qsizetype dot = path.lastIndexOf(u'.');
  return dot > path.lastIndexOf(u'/') + 1 ? path.first(dot) : path;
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

LinkResolver::LinkResolver(const QList<LinkableNote> &notes) {
  // The first note of a path or an ID in the order of the paths wins.
  QList<LinkableNote> sorted = notes;
  std::ranges::sort(sorted, {}, &LinkableNote::path);
  for (const LinkableNote &note : std::as_const(sorted)) {
    const QString name = nameOf(note.path);
    const QStringList keys{comparisonKey(note.path),
                           comparisonKey(withoutExtension(note.path))};
    for (const QString &key : keys) {
      if (!m_byPath.contains(key)) {
        m_byPath.insert(key, note.path);
      }
    }
    m_byName.insert(comparisonKey(name), note.path);
    if (const QString stem = withoutExtension(name); stem != name) {
      m_byName.insert(comparisonKey(stem), note.path);
    }
    if (!note.noteId.isEmpty() &&
        !m_byId.contains(comparisonKey(note.noteId))) {
      m_byId.insert(comparisonKey(note.noteId), note.path);
    }
  }
}

ResolvedLink LinkResolver::resolve(const LinkTarget &link) const {
  const QString raw = link.target.trimmed();
  if (hasUriScheme(raw)) {
    return {.kind = LinkKind::Outside, .path = raw, .heading = {}};
  }
  // LINK-09
  const QString decoded =
      decodeEntities(QUrl::fromPercentEncoding(raw.toUtf8()));
  const qsizetype hash = decoded.indexOf(u'#');
  const QString target = hash < 0 ? decoded : decoded.first(hash);
  ResolvedLink resolved{.kind = LinkKind::Invalid,
                        .path = {},
                        .heading =
                            hash < 0 ? QString() : decoded.sliced(hash + 1)};
  if (target.isEmpty()) {
    // LINK-06: a heading of the note that holds the link.
    if (!resolved.heading.isEmpty()) {
      resolved.kind = LinkKind::Note;
      resolved.path = link.notePath;
    }
    return resolved;
  }
  if (const std::optional<QString> note =
          noteFor(target, parentOf(link.notePath))) {
    resolved.kind = LinkKind::Note;
    resolved.path = *note;
  } else if (const std::optional<QString> folder =
                 pathOf(target, parentOf(link.notePath));
             target.endsWith(u'/') && folder) {
    resolved.kind = LinkKind::Folder;
    resolved.path = *folder;
  }
  return resolved;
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
  if (target.startsWith(u'/') || target.contains(u'/') ||
      target.contains(u"..")) {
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
