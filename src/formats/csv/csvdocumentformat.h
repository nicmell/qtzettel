#pragma once

#include "documentformat.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <QStringList>

#include <expected>
#include <optional>

// The format with the ID csv, by plans/csv/csv-in-qtzettel.md.
class CsvDocumentFormat final : public DocumentFormat {
  Q_DECLARE_TR_FUNCTIONS(CsvDocumentFormat)

public:
  CsvDocumentFormat() = default;

  [[nodiscard]] QString id() const override;
  [[nodiscard]] QStringList extensions() const override;
  [[nodiscard]] qint64 factsLimit() const override;
  [[nodiscard]] QByteArray
  factsVersion(const FactsContext &context) const override;
  [[nodiscard]] DocumentFacts
  readFacts(const FactsSource &source,
            const FactsContext &context) const override;
  // C34: a record of three empty fields and LF.
  [[nodiscard]] std::expected<NewFile, QString>
  newFile(const NewFileRequest &request) const override;
  [[nodiscard]] std::optional<MergedFile>
  merged(const FileVersions &versions) const override;

  // The counts of a table for the user, such as "5 columns, 214 rows".
  [[nodiscard]] static QString countsText(qsizetype columns, qsizetype rows);
};
