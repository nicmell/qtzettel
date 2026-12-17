#include "formatregistry.h"

#include "filenames.h"

#include <QStringList>

#include <algorithm>
#include <utility>

namespace {

QString keyOf(QStringView extension) {
  return extension.toString().toCaseFolded();
}

} // namespace

std::expected<void, QString>
FormatRegistry::add(std::unique_ptr<DocumentFormat> format) {
  const QString id = format->id();
  if (this->format(id) != nullptr) {
    return std::unexpected(tr("Two formats have the ID %1").arg(id));
  }
  const QStringList extensions = format->extensions();
  for (const QString &extension : extensions) {
    if (const DocumentFormat *other = m_byExtension.value(keyOf(extension))) {
      return std::unexpected(tr("The formats %1 and %2 both have the "
                                "extension %3")
                                 .arg(other->id(), id, extension));
    }
  }
  for (const QString &extension : extensions) {
    m_byExtension.insert(keyOf(extension), format.get());
  }
  m_formats.push_back(std::move(format));
  return {};
}

const DocumentFormat *FormatRegistry::formatOf(QStringView fileName) const {
  const QStringView extension = FileNames::extensionOf(fileName);
  return extension.isEmpty() ? nullptr : m_byExtension.value(keyOf(extension));
}

const DocumentFormat *FormatRegistry::format(QStringView id) const {
  const auto found = std::ranges::find_if(
      m_formats, [id](const auto &format) { return format->id() == id; });
  return found != m_formats.cend() ? found->get() : nullptr;
}

const DocumentFormat *FormatRegistry::noteFormat() const {
  const auto found = std::ranges::find_if(
      m_formats, [](const auto &format) { return format->isNote(); });
  return found != m_formats.cend() ? found->get() : nullptr;
}
