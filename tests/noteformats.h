#pragma once

#include "documentformat.h"
#include "formatregistry.h"
#include "markdownformat.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <memory>
#include <tuple>
#include <utility>

// The formats of the app, for the tests of the types that take a registry.
inline const FormatRegistry &noteFormats() {
  static const FormatRegistry formats = [] {
    FormatRegistry made;
    // The only format: nothing can refuse it.
    std::ignore = made.add(std::make_unique<MarkdownFormat>());
    return made;
  }();
  return formats;
}

// A format of a test, whose facts hold the file name as title.
class TestFormat final : public DocumentFormat {
public:
  TestFormat(QString id, QStringList extensions)
      : m_id(std::move(id)), m_extensions(std::move(extensions)) {}

  [[nodiscard]] QString id() const override { return m_id; }
  [[nodiscard]] QStringList extensions() const override { return m_extensions; }
  [[nodiscard]] qint64 factsLimit() const override { return 1024; }
  [[nodiscard]] QByteArray factsVersion(const FactsContext &) const override {
    return m_id.toUtf8();
  }
  [[nodiscard]] DocumentFacts readFacts(const FactsSource &source,
                                        const FactsContext &) const override {
    DocumentFacts facts;
    facts.title = source.fileName;
    return facts;
  }

private:
  QString m_id;
  QStringList m_extensions;
};

// The ID of `format`, or an empty text for none.
inline QString idOf(const DocumentFormat *format) {
  return format != nullptr ? format->id() : QString();
}
