#include "appconfiguration.h"

#include <QAnyStringView>
#include <QMetaEnum>
#include <QVariant>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

constexpr int previewLineLimit = 5;

constexpr QAnyStringView listLayoutKey = u"list/layout";
constexpr QAnyStringView rowTextKey = u"list/rowText";
constexpr QAnyStringView previewShownKey = u"list/previewShown";
constexpr QAnyStringView previewLinesKey = u"list/previewLines";
constexpr QAnyStringView sortKeyKey = u"list/sortKey";
constexpr QAnyStringView sortDescendingKey = u"list/sortDescending";
constexpr QAnyStringView otherFilesKey = u"list/otherFiles";
constexpr QAnyStringView attributeKeysKey = u"sidebar/attributeKeys";
constexpr QAnyStringView inlineMathKey = u"viewer/inlineMath";
constexpr QAnyStringView opensInEditModeKey = u"editor/opensInEditMode";
constexpr QAnyStringView autoSaveKey = u"editor/autoSave";
constexpr QAnyStringView autoSavePauseKey = u"editor/autoSavePause";
constexpr QAnyStringView firstCursorKey = u"editor/firstCursor";
constexpr QAnyStringView lineWrapKey = u"editor/lineWrap";
constexpr QAnyStringView coloringKey = u"editor/coloring";
constexpr QAnyStringView triggersKey = u"editor/triggers";
constexpr QAnyStringView linkStyleKey = u"editor/linkStyle";
constexpr QAnyStringView linksFromRootKey = u"editor/linksFromRoot";
constexpr QAnyStringView gitHubLoginKey = u"github/login";
constexpr QAnyStringView gitHubNameKey = u"github/name";
constexpr QAnyStringView gitHubEmailKey = u"github/email";

// Q-28
constexpr int defaultAutoSavePause = 2000;
constexpr int maxAutoSavePause = 60'000;

// An enum is stored by the name of its value.
template <typename Enum>
Enum enumValue(const QSettings &settings, QAnyStringView key, Enum fallback) {
  bool known = false;
  const int value = QMetaEnum::fromType<Enum>().keyToValue(
      settings.value(key).toString().toLatin1().constData(), &known);
  return known ? static_cast<Enum>(value) : fallback;
}

template <typename Enum>
void setEnumValue(QSettings &settings, QAnyStringView key, Enum value) {
  settings.setValue(key,
                    QString::fromLatin1(QMetaEnum::fromType<Enum>().valueToKey(
                        static_cast<quint64>(value))));
}

// Without empty keys and repeated keys.
QStringList keysIn(const QStringList &keys) {
  QStringList kept;
  for (const QString &key : keys) {
    if (const QString trimmed = key.trimmed();
        !trimmed.isEmpty() && !kept.contains(trimmed)) {
      kept.append(trimmed);
    }
  }
  return kept;
}

int previewLinesIn(int lines) { return std::clamp(lines, 1, previewLineLimit); }

int autoSavePauseIn(int milliseconds) {
  return std::clamp(milliseconds, 1, maxAutoSavePause);
}

SortKey coreKeyOf(AppConfiguration::SortKey key) {
  switch (key) {
  case AppConfiguration::SortKey::Title:
    return SortKey::Title;
  case AppConfiguration::SortKey::Modified:
    return SortKey::Modified;
  case AppConfiguration::SortKey::Created:
    return SortKey::Created;
  case AppConfiguration::SortKey::Words:
    return SortKey::Words;
  case AppConfiguration::SortKey::FileName:
    return SortKey::FileName;
  case AppConfiguration::SortKey::OpenCount:
    return SortKey::OpenCount;
  }
  return SortKey::Modified;
}

} // namespace

AppConfiguration::AppConfiguration(const QString &path, QObject *parent)
    : QObject(parent), m_settings(path, QSettings::IniFormat),
      m_listLayout(enumValue(m_settings, listLayoutKey, ListLayout::Normal)),
      m_rowText(enumValue(m_settings, rowTextKey, RowText::Title)),
      m_previewShown(m_settings.value(previewShownKey, true).toBool()),
      m_previewLines(
          previewLinesIn(m_settings.value(previewLinesKey, 1).toInt())),
      m_sortKey(enumValue(m_settings, sortKeyKey, SortKey::Modified)),
      m_sortDescending(m_settings.value(sortDescendingKey, true).toBool()),
      m_showsOtherFiles(m_settings.value(otherFilesKey, false).toBool()),
      m_attributeKeys(
          keysIn(m_settings.value(attributeKeysKey).toStringList())),
      m_inlineMath(m_settings.value(inlineMathKey, true).toBool()),
      m_opensInEditMode(m_settings.value(opensInEditModeKey, false).toBool()),
      m_autoSave(m_settings.value(autoSaveKey, true).toBool()),
      m_autoSavePause(autoSavePauseIn(
          m_settings.value(autoSavePauseKey, defaultAutoSavePause).toInt())),
      m_firstCursor(
          enumValue(m_settings, firstCursorKey, FirstCursor::LastEdit)),
      m_lineWrap(m_settings.value(lineWrapKey, true).toBool()),
      m_coloring(m_settings.value(coloringKey, true).toBool()),
      m_triggers(m_settings.value(triggersKey, true).toBool()),
      m_linkStyle(enumValue(m_settings, linkStyleKey, LinkStyle::WikiName)),
      m_linksFromRoot(m_settings.value(linksFromRootKey, false).toBool()) {}

bool AppConfiguration::triggers() const { return m_triggers; }

void AppConfiguration::setTriggers(bool enabled) {
  if (enabled == m_triggers) {
    return;
  }
  m_triggers = enabled;
  m_settings.setValue(triggersKey, enabled);
  Q_EMIT editorChanged();
}

AppConfiguration::LinkStyle AppConfiguration::linkStyle() const {
  return m_linkStyle;
}

void AppConfiguration::setLinkStyle(LinkStyle style) {
  if (style == m_linkStyle) {
    return;
  }
  m_linkStyle = style;
  setEnumValue(m_settings, linkStyleKey, style);
  Q_EMIT editorChanged();
}

bool AppConfiguration::linksFromRoot() const { return m_linksFromRoot; }

void AppConfiguration::setLinksFromRoot(bool fromRoot) {
  if (fromRoot == m_linksFromRoot) {
    return;
  }
  m_linksFromRoot = fromRoot;
  m_settings.setValue(linksFromRootKey, fromRoot);
  Q_EMIT editorChanged();
}

LinkFormat AppConfiguration::linkFormat() const {
  switch (m_linkStyle) {
  case LinkStyle::WikiNameAndTitle:
    return LinkFormat::WikiNameAndTitle;
  case LinkStyle::Markdown:
    return LinkFormat::Markdown;
  case LinkStyle::WikiName:
    return LinkFormat::WikiName;
  }
  return LinkFormat::WikiName;
}

bool AppConfiguration::coloring() const { return m_coloring; }

void AppConfiguration::setColoring(bool colors) {
  if (colors == m_coloring) {
    return;
  }
  m_coloring = colors;
  m_settings.setValue(coloringKey, colors);
  Q_EMIT editorChanged();
}

bool AppConfiguration::opensInEditMode() const { return m_opensInEditMode; }

void AppConfiguration::setOpensInEditMode(bool opens) {
  if (opens == m_opensInEditMode) {
    return;
  }
  m_opensInEditMode = opens;
  m_settings.setValue(opensInEditModeKey, opens);
  Q_EMIT editorChanged();
}

bool AppConfiguration::autoSave() const { return m_autoSave; }

void AppConfiguration::setAutoSave(bool enabled) {
  if (enabled == m_autoSave) {
    return;
  }
  m_autoSave = enabled;
  m_settings.setValue(autoSaveKey, enabled);
  Q_EMIT editorChanged();
}

int AppConfiguration::autoSavePause() const { return m_autoSavePause; }

void AppConfiguration::setAutoSavePause(int milliseconds) {
  milliseconds = autoSavePauseIn(milliseconds);
  if (milliseconds == m_autoSavePause) {
    return;
  }
  m_autoSavePause = milliseconds;
  m_settings.setValue(autoSavePauseKey, milliseconds);
  Q_EMIT editorChanged();
}

AppConfiguration::FirstCursor AppConfiguration::firstCursor() const {
  return m_firstCursor;
}

void AppConfiguration::setFirstCursor(FirstCursor cursor) {
  if (cursor == m_firstCursor) {
    return;
  }
  m_firstCursor = cursor;
  setEnumValue(m_settings, firstCursorKey, cursor);
  Q_EMIT editorChanged();
}

bool AppConfiguration::lineWrap() const { return m_lineWrap; }

void AppConfiguration::setLineWrap(bool wraps) {
  if (wraps == m_lineWrap) {
    return;
  }
  m_lineWrap = wraps;
  m_settings.setValue(lineWrapKey, wraps);
  Q_EMIT editorChanged();
}

bool AppConfiguration::inlineMath() const { return m_inlineMath; }

void AppConfiguration::setInlineMath(bool enabled) {
  if (enabled == m_inlineMath) {
    return;
  }
  m_inlineMath = enabled;
  m_settings.setValue(inlineMathKey, enabled);
  Q_EMIT inlineMathChanged();
}

AppConfiguration::ListLayout AppConfiguration::listLayout() const {
  return m_listLayout;
}

void AppConfiguration::setListLayout(ListLayout layout) {
  if (layout == m_listLayout) {
    return;
  }
  m_listLayout = layout;
  setEnumValue(m_settings, listLayoutKey, layout);
  Q_EMIT listLayoutChanged();
}

AppConfiguration::RowText AppConfiguration::rowText() const {
  return m_rowText;
}

void AppConfiguration::setRowText(RowText text) {
  if (text == m_rowText) {
    return;
  }
  m_rowText = text;
  setEnumValue(m_settings, rowTextKey, text);
  Q_EMIT rowTextChanged();
}

bool AppConfiguration::previewShown() const { return m_previewShown; }

void AppConfiguration::setPreviewShown(bool shown) {
  if (shown == m_previewShown) {
    return;
  }
  m_previewShown = shown;
  m_settings.setValue(previewShownKey, shown);
  Q_EMIT previewChanged();
}

int AppConfiguration::previewLines() const { return m_previewLines; }

int AppConfiguration::maxPreviewLines() { return previewLineLimit; }

void AppConfiguration::setPreviewLines(int lines) {
  lines = previewLinesIn(lines);
  if (lines == m_previewLines) {
    return;
  }
  m_previewLines = lines;
  m_settings.setValue(previewLinesKey, lines);
  Q_EMIT previewChanged();
}

AppConfiguration::SortKey AppConfiguration::sortKey() const {
  return m_sortKey;
}

void AppConfiguration::setSortKey(SortKey key) {
  if (key == m_sortKey) {
    return;
  }
  m_sortKey = key;
  setEnumValue(m_settings, sortKeyKey, key);
  Q_EMIT sortChanged();
}

bool AppConfiguration::sortDescending() const { return m_sortDescending; }

void AppConfiguration::setSortDescending(bool descending) {
  if (descending == m_sortDescending) {
    return;
  }
  m_sortDescending = descending;
  m_settings.setValue(sortDescendingKey, descending);
  Q_EMIT sortChanged();
}

bool AppConfiguration::showsOtherFiles() const { return m_showsOtherFiles; }

void AppConfiguration::setShowsOtherFiles(bool shown) {
  if (shown == m_showsOtherFiles) {
    return;
  }
  m_showsOtherFiles = shown;
  m_settings.setValue(otherFilesKey, shown);
  Q_EMIT showsOtherFilesChanged();
}

QStringList AppConfiguration::attributeKeys() const { return m_attributeKeys; }

void AppConfiguration::setAttributeKeys(const QStringList &keys) {
  const QStringList kept = keysIn(keys);
  if (kept == m_attributeKeys) {
    return;
  }
  m_attributeKeys = kept;
  m_settings.setValue(attributeKeysKey, kept);
  Q_EMIT attributeKeysChanged();
}

DocumentOrder AppConfiguration::noteOrder() const {
  return {.key = coreKeyOf(m_sortKey),
          .direction =
              m_sortDescending ? Qt::DescendingOrder : Qt::AscendingOrder};
}

GitHubAccount AppConfiguration::gitHubAccount() const {
  return {.login = m_settings.value(gitHubLoginKey).toString(),
          .name = m_settings.value(gitHubNameKey).toString(),
          .email = m_settings.value(gitHubEmailKey).toString()};
}

void AppConfiguration::setGitHubAccount(const GitHubAccount &account) {
  m_settings.setValue(gitHubLoginKey, account.login);
  m_settings.setValue(gitHubNameKey, account.name);
  m_settings.setValue(gitHubEmailKey, account.email);
}
