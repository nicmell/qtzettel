#include "fakeformat.h"

#include "fileoperations.h"

#include <QUrl>

#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

FakeFormat::FakeFormat(QString id, QString extension)
    : m_id(std::move(id)), m_extension(std::move(extension)) {}

QString FakeFormat::id() const { return m_id; }

QStringList FakeFormat::extensions() const { return {m_extension}; }

qint64 FakeFormat::factsLimit() const { return 1'000'000; }

QByteArray FakeFormat::factsVersion(const FactsContext & /*context*/) const {
  return "1"_ba;
}

DocumentFacts FakeFormat::readFacts(const FactsSource &source,
                                    const FactsContext & /*context*/) const {
  DocumentFacts facts;
  facts.title = source.fileName.section(u'.', 0, -2);
  facts.text = QString::fromUtf8(source.file->readAll());
  return facts;
}

std::expected<void, QString> addFakeFormats(FormatRegistry &registry,
                                            FormatViews &views) {
  for (const auto &[id, extension] :
       {std::pair{u"fake"_s, u"fake"_s}, std::pair{u"viewless"_s, u"noview"_s},
        std::pair{u"broken"_s, u"broken"_s}}) {
    if (auto added = registry.add(std::make_unique<FakeFormat>(id, extension));
        !added) {
      return added;
    }
  }
  if (auto added =
          views.add({.formatId = u"fake"_s,
                     .icon = {},
                     .view = QUrl(u"qrc:/qt/qml/QtZettel/Fake/FakeView.qml"_s),
                     .panels = {},
                     .configuration = {},
                     .newLabel = {}});
      !added) {
    return added;
  }
  return views.add(
      {.formatId = u"broken"_s,
       .icon = {},
       .view = QUrl(u"qrc:/qt/qml/QtZettel/Fake/MissingView.qml"_s),
       .panels = {},
       .configuration = {},
       .newLabel = {}});
}
