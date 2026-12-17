#pragma once

#include "documentformat.h"
#include "formatregistry.h"
#include "formatviews.h"

#include <QString>

// A format of the tests: the text of a file, with no marks and no new files.
class FakeFormat : public DocumentFormat {
public:
  FakeFormat(QString id, QString extension);

  [[nodiscard]] QString id() const override;
  [[nodiscard]] QStringList extensions() const override;
  [[nodiscard]] qint64 factsLimit() const override;
  [[nodiscard]] QByteArray
  factsVersion(const FactsContext &context) const override;
  [[nodiscard]] DocumentFacts
  readFacts(const FactsSource &source,
            const FactsContext &context) const override;

private:
  QString m_id;
  QString m_extension;
};

// The formats of the tests: "fake" for *.fake, with a view of one text field
// and one action, and no panel; "viewless" for *.noview, with no view; and
// "broken" for *.broken, whose view does not load.
std::expected<void, QString> addFakeFormats(FormatRegistry &registry,
                                            FormatViews &views);
