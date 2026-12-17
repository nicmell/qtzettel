#pragma once

#include "documentformat.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <QStringList>

#include <QStringView>

#include <optional>

// The ID of ImageFormat.
inline constexpr QStringView imageFormatId = u"image";

// The format with the ID image: the image files that a reader of this device
// knows (IMG-01).
class ImageFormat final : public DocumentFormat {
  Q_DECLARE_TR_FUNCTIONS(ImageFormat)

public:
  // Loads the image plugins, to find the extensions that this device reads.
  ImageFormat();

  [[nodiscard]] QString id() const override;
  [[nodiscard]] QStringList extensions() const override;
  [[nodiscard]] qint64 factsLimit() const override;
  [[nodiscard]] QByteArray
  factsVersion(const FactsContext &context) const override;
  [[nodiscard]] DocumentFacts
  readFacts(const FactsSource &source,
            const FactsContext &context) const override;
  // The local image, with the other one as a conflict copy.
  [[nodiscard]] std::optional<MergedFile>
  merged(const FileVersions &versions) const override;

private:
  QStringList m_extensions;
};
