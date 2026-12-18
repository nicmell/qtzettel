#pragma once

#include "documentformat.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <optional>

// The ID of PdfFormat.
inline constexpr QStringView pdfFormatId = u"pdf";

// The format with the ID pdf. PDF-11: the second pass of the index reads the
// title, the number of pages and the text of a file.
class PdfFormat final : public DocumentFormat {
  Q_DECLARE_TR_FUNCTIONS(PdfFormat)

public:
  [[nodiscard]] QString id() const override;
  [[nodiscard]] QStringList extensions() const override;
  [[nodiscard]] qint64 factsLimit() const override;
  [[nodiscard]] bool readsFactsLater() const override;
  [[nodiscard]] QByteArray
  factsVersion(const FactsContext &context) const override;
  [[nodiscard]] DocumentFacts
  readFacts(const FactsSource &source,
            const FactsContext &context) const override;
  // The local file, with the other one as a conflict copy.
  [[nodiscard]] std::optional<MergedFile>
  merged(const FileVersions &versions) const override;
};
