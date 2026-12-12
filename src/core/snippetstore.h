#pragma once

#include "apppaths.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringView>

#include <expected>

// SNIP-01: a short name, and the text that it stands for.
struct Snippet {
  QString name;
  QString expansion;
};

// Q-21: the text snippets, in the JSON file AppPaths::snippets() of the data
// folder, which sync does not carry.
class SnippetStore {
  Q_DECLARE_TR_FUNCTIONS(SnippetStore)

public:
  SnippetStore() = delete;

  // SNIP-03: with no file, the snippet that the app ships. A file that is
  // not a JSON object with a list `snippets` is an error.
  static std::expected<QList<Snippet>, QString> load(const AppPaths &paths);
  static std::expected<void, QString> save(const AppPaths &paths,
                                           const QList<Snippet> &snippets);
  // SNIP-02: `expansion` with each date pattern in double dollar signs as
  // QDateTime::toString() writes `now` with it, and each $uuid$ as a new UUID.
  static QString expand(QStringView expansion, const QDateTime &now);
};
