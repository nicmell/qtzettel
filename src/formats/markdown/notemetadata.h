#pragma once

#include "documentfacts.h"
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

// The facts of a note, with what only the app reads of it.
struct NoteMetadata : DocumentFacts {
  // The sources of the images, as written.
  QStringList images;
  int readingMinutes = 0;
};

// The metadata of a note of the repository that `config` belongs to.
NoteMetadata readMetadata(const NoteSource &note,
                          const RepositoryConfig &config,
                          TitleSource titleSource);

// The headings of `document`, in their order. NAV-28: a code block holds none.
QList<NoteHeading> headingsOf(const MarkdownDocument &document);

// The text of `nodes` with no marks. A footnote reference adds no text.
QString plainTextOf(const QList<InlineNode> &nodes);
