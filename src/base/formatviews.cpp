#include "formatviews.h"

#include <algorithm>

using namespace Qt::StringLiterals;

FormatViews::FormatViews(QObject *parent) : QObject(parent) {}

std::expected<void, QString> FormatViews::add(FormatView view) {
  if (view.formatId.isEmpty()) {
    return std::unexpected(tr("A view names no format"));
  }
  if (std::ranges::contains(m_views, view.formatId, &FormatView::formatId)) {
    return std::unexpected(
        tr("The format %1 has a view already").arg(view.formatId));
  }
  m_views.append(std::move(view));
  return {};
}

FormatView FormatViews::viewOf(const QString &formatId) const {
  const auto found =
      std::ranges::find(m_views, formatId, &FormatView::formatId);
  return found != m_views.cend() ? *found : FormatView{};
}

QUrl FormatViews::iconOf(const QString &formatId) const {
  const QUrl icon = viewOf(formatId).icon;
  return icon.isEmpty() ? QUrl(u"qrc:/qt/qml/QtZettel/Base/icons/file.svg"_s)
                        : icon;
}

QList<QUrl> FormatViews::configurations() const {
  QList<QUrl> sections;
  for (const FormatView &view : m_views) {
    if (!view.configuration.isEmpty()) {
      sections.append(view.configuration);
    }
  }
  return sections;
}

QList<NewDocumentEntry> FormatViews::newDocuments() const {
  QList<NewDocumentEntry> entries;
  for (const FormatView &view : m_views) {
    if (!view.newLabel.isEmpty()) {
      entries.append({.formatId = view.formatId,
                      .label = view.newLabel,
                      .icon = view.icon});
    }
  }
  return entries;
}
