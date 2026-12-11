#pragma once

#include <QString>
#include <QUuid>

// BIN-02: an expiry of 0 days keeps the items of the bin forever.
inline constexpr int defaultBinExpiryDays = 7;
inline constexpr int maxBinExpiryDays = 30;

// Where the title of a note comes from.
enum class TitleSource {
  Default,
  Frontmatter,
  FirstHeading,
  FileName,
  FirstLine
};

// The properties of a repository that the user sets.
struct RepositoryProperties {
  QString icon;
  QString defaultText = QStringLiteral("# $title$\n\n");
  // A pattern with the letters of SimpleDateFormat of Java. Empty: no date in
  // the names of new notes.
  QString dateFormat;
  QString extension = QStringLiteral("md");
  TitleSource titleSource = TitleSource::Default;
  int binExpiryDays = defaultBinExpiryDays;
};

struct Repository {
  QUuid id;
  QString title;
  bool hidden = false;
  RepositoryProperties properties;
};

// A note of a repository, with its path relative to the root of the repository.
struct NoteLocation {
  QUuid repository;
  QString path;
};
