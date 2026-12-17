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
  // D25: the key `pin` or `bookmark` of the frontmatter.
  [[nodiscard]] std::expected<QByteArray, QString>
  withMark(QByteArrayView bytes, Mark mark, bool marked) const override;
  // NOTE-04 and Q-02: the default text of the repository, in UTF-8. Its
  // variable `$filename$` gives the free name, which the file takes.
  [[nodiscard]] std::expected<NewFile, QString>
  newFile(const NewFileRequest &request) const override;
};

// A note that the user asks for, with the title that the user typed.
struct NewNote {
  QString folder;
  QString title;
  // None: the default text of the repository.
  std::optional<QString> text = std::nullopt;
};

// Writes the file of MarkdownFormat::newFile(), or `note.text` in UTF-8 under
// the same name. Returns its path.
std::expected<QString, QString>
createNote(FileStore &store, const NewNote &note,
           const RepositoryProperties &properties, const QDateTime &now);
