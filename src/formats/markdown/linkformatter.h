#pragma once

#include <QString>
#include <QStringView>

// LINK-12: the formats of the note links that edit mode inserts.
enum class LinkFormat {
  // `[[filename]]`
  WikiName,
  // `[[filename|title]]`
  WikiNameAndTitle,
  // `[title](filename.md)`
  Markdown,
};

// A note that a link names.
struct LinkedNote {
  QString path;
  QString title;
};

class LinkFormatter {
public:
  LinkFormatter() = delete;

  // The link to `note` in the note at `from`. With `fromRoot` (LINK-13), the
  // target starts at the root of the repository. Else a Markdown link starts
  // at the folder of `from`, and a wiki link holds the name of the note.
  static QString noteLink(const LinkedNote &note, const QString &from,
                          LinkFormat format, bool fromRoot);
  // LINK-09: `[text](target)`, with each space of the target as %20.
  static QString markdownLink(QStringView text, QStringView target);
};
