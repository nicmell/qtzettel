#pragma once

#include "documentformat.h"

#include <QCoreApplication>
#include <QHash>
#include <QString>
#include <QStringView>

#include <expected>
#include <memory>
#include <vector>

// The formats of the app. It owns them.
class FormatRegistry {
  Q_DECLARE_TR_FUNCTIONS(FormatRegistry)

public:
  // Refuses a format with the ID or one of the extensions of another one.
  std::expected<void, QString> add(std::unique_ptr<DocumentFormat> format);
  // FMT-02: the format of the extension of `fileName`, in any letter case, or
  // null.
  [[nodiscard]] const DocumentFormat *formatOf(QStringView fileName) const;
  // The format with `id`, or null.
  [[nodiscard]] const DocumentFormat *format(QStringView id) const;
  // The format with isNote(), or null. The app registers exactly one.
  [[nodiscard]] const DocumentFormat *noteFormat() const;

private:
  std::vector<std::unique_ptr<DocumentFormat>> m_formats;
  // By case-folded extension.
  QHash<QString, const DocumentFormat *> m_byExtension;
};
