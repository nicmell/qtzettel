#pragma once

#include "documentformat.h"
#include "filestore.h"
#include "repository.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QString>

#include <expected>
#include <optional>

// The format of the notes: Markdown and plain text.
class MarkdownFormat final : public DocumentFormat {
  Q_DECLARE_TR_FUNCTIONS(MarkdownFormat)

public:
  [[nodiscard]] QString id() const override;
  // REPO-07
  [[nodiscard]] QStringList extensions() const override;
  [[nodiscard]] bool isNote() const override;
  [[nodiscard]] qint64 factsLimit() const override;
  [[nodiscard]] QByteArray
  factsVersion(const FactsContext &context) const override;
  [[nodiscard]] DocumentFacts
  readFacts(const FactsSource &source,
            const FactsContext &context) const override;
};

// A note that the user asks for, with the title that the user typed.
struct NewNote {
  QString folder;
  QString title;
  // None: the default text of the repository.
  std::optional<QString> text = std::nullopt;
};

// NOTE-04 and Q-02: writes the new note in UTF-8, with its text or the default
// text of `properties`. The variable `$filename$` of the default text gives
// the first free name of the folder, which the note takes. Returns its path.
std::expected<QString, QString>
createNote(FileStore &store, const NewNote &note,
           const RepositoryProperties &properties, const QDateTime &now);
