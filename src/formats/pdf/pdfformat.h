#pragma once

#include "documentformat.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <optional>

// The ID of PdfFormat.
inline constexpr QStringView pdfFormatId = u"pdf";

// The format with the ID pdf. The index keeps the name of a PDF file only.
class PdfFormat final : public DocumentFormat {
public:
  [[nodiscard]] QString id() const override;
  [[nodiscard]] QStringList extensions() const override;
  [[nodiscard]] qint64 factsLimit() const override;
  [[nodiscard]] QByteArray
  factsVersion(const FactsContext &context) const override;
  [[nodiscard]] DocumentFacts
  readFacts(const FactsSource &source,
            const FactsContext &context) const override;
  // The local file, with the other one as a conflict copy.
  [[nodiscard]] std::optional<MergedFile>
  merged(const FileVersions &versions) const override;
};
