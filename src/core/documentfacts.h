#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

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

// What the index stores of one document.
struct DocumentFacts {
  QString title;
  QString noteId;
  // Invalid when the format gives none: the index then uses the modification
  // time of the file.
  QDateTime created;
  QList<NoteName> tags;
  QList<NoteName> authors;
  QList<NoteAttribute> attributes;
  bool pinned = false;
  bool bookmarked = false;
  // The targets of the wiki links, and of the links and the images with no
  // URI scheme, as written.
  QStringList links;
  QList<NoteHeading> headings;
  int words = 0;
  int characters = 0;
  QString preview;
  // The content as plain text, for the search.
  QString text;
};
