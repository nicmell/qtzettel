#pragma once

#include "documentformat.h"

// The format of the notes: Markdown and plain text.
class MarkdownFormat final : public DocumentFormat {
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
