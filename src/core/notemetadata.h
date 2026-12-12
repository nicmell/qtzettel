#pragma once

#include "markdowndocument.h"
#include "repository.h"
#include "repositoryconfig.h"

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

// A note file, as the index reads it.
struct NoteSource {
  // With its extension.
  QString fileName;
  QDateTime modified;
  QString text;
};

// A tag or an author.
struct NoteName {
  // As the note writes it.
  QString display;
  // From comparisonKey().
  QString key;
};

// A key of the frontmatter with a scalar or a list value.
struct NoteAttribute {
  QString key;
  QStringList values;
};

struct NoteHeading {
  int level = 0;
  QString text;
  QString slug;
  // The 0-based line of the heading in the file.
  int line = 0;
};

struct NoteMetadata {
  QString title;
  QString noteId;
  QDateTime created;
  QList<NoteName> tags;
  QList<NoteName> authors;
  QList<NoteAttribute> attributes;
  bool pinned = false;
  bool bookmarked = false;
  // The targets of the wiki links and of the links with no URI scheme, as
  // written.
  QStringList links;
  // The sources of the images, as written.
  QStringList images;
  QList<NoteHeading> headings;
  int words = 0;
  int characters = 0;
  int readingMinutes = 0;
  QString preview;
  // The body as plain text, for the search.
  QString plainText;
};

// The metadata of a note of the repository that `config` belongs to.
NoteMetadata readMetadata(const NoteSource &note,
                          const RepositoryConfig &config,
                          TitleSource titleSource);

// The headings of `document`, in their order. NAV-28: a code block holds none.
QList<NoteHeading> headingsOf(const MarkdownDocument &document);

// LINK-10: true for a target such as `https://x` or `obsidian:open`.
bool hasUriScheme(QStringView target);
