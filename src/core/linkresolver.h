#pragma once

#include "documentfacts.h"

#include <QHash>
#include <QList>
#include <QMultiHash>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <optional>

// A document that a link can name.
struct LinkableDocument {
  QString path;
  QString noteId;
  // LST-05: a link with no extension names a note only.
  bool isNote = true;
};

enum class LinkKind {
  // A document of a registered format.
  Note,
  // LINK-05
  Folder,
  // LINK-10
  Outside,
  // LINK-11
  Invalid,
};

struct ResolvedLink {
  LinkKind kind = LinkKind::Invalid;
  // Note: the path of the document. Folder: the path of the folder, empty for
  // the root. Outside: the target as written.
  QString path;
  // LINK-06: the text after the first #, decoded. For a note, a heading.
  QString fragment;
};

// A link target, and the note that holds the link.
struct LinkTarget {
  QString target;
  QString notePath;
};

// Turns the target of a link into a document, a folder, an outside link or an
// invalid link, among the documents of one repository.
class LinkResolver {
public:
  explicit LinkResolver(const QList<LinkableDocument> &documents);

  [[nodiscard]] ResolvedLink resolve(const LinkTarget &link) const;

private:
  // The note of `target`, a link of a note in `folder`.
  [[nodiscard]] std::optional<QString> noteFor(const QString &target,
                                               const QString &folder) const;
  // LINK-05: the folder of `target`, when it holds a note.
  [[nodiscard]] std::optional<QString> folderFor(const QString &target,
                                                 const QString &folder) const;

  // Each map holds comparisonKey() of its keys.
  QHash<QString, QString> m_byId;
  QHash<QString, QString> m_byPath;
  QMultiHash<QString, QString> m_byName;
  QHash<QString, QString> m_folders;
};

// LINK-07: the heading of `headings` that `reference` names by its text or by
// its slug.
std::optional<NoteHeading> findHeading(const QList<NoteHeading> &headings,
                                       QStringView reference);

// LINK-10: true for a target such as `https://x` or `obsidian:open`.
bool hasUriScheme(QStringView target);
