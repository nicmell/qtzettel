#include "repositoryeditor.h"

#include <QStringList>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {

using EditorSource = RepositoryEditor::TitleSource;

EditorSource editorSourceOf(TitleSource source) {
  switch (source) {
  case TitleSource::Default:
    return EditorSource::Default;
  case TitleSource::Frontmatter:
    return EditorSource::Frontmatter;
  case TitleSource::FirstHeading:
    return EditorSource::FirstHeading;
  case TitleSource::FileName:
    return EditorSource::FileName;
  case TitleSource::FirstLine:
    return EditorSource::FirstLine;
  }
  return EditorSource::Default;
}

TitleSource titleSourceOf(EditorSource source) {
  switch (source) {
  case EditorSource::Default:
    return TitleSource::Default;
  case EditorSource::Frontmatter:
    return TitleSource::Frontmatter;
  case EditorSource::FirstHeading:
    return TitleSource::FirstHeading;
  case EditorSource::FileName:
    return TitleSource::FileName;
  case EditorSource::FirstLine:
    return TitleSource::FirstLine;
  }
  return TitleSource::Default;
}

QStringList linesOf(const QString &text) {
  QStringList lines;
  const QStringList split = text.split(u'\n');
  for (const QString &line : split) {
    if (const QString trimmed = line.trimmed(); !trimmed.isEmpty()) {
      lines.append(trimmed);
    }
  }
  return lines;
}

} // namespace

RepositoryEditor::RepositoryEditor(QObject *parent) : QObject(parent) {}

Workspace *RepositoryEditor::workspace() const { return m_workspace; }

void RepositoryEditor::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  m_workspace = workspace;
  Q_EMIT workspaceChanged();
  load();
}

QString RepositoryEditor::repositoryId() const { return m_repositoryId; }

void RepositoryEditor::setRepositoryId(const QString &id) {
  if (id == m_repositoryId) {
    return;
  }
  m_repositoryId = id;
  Q_EMIT repositoryIdChanged();
  load();
}

QString RepositoryEditor::title() const { return m_settings.title; }

void RepositoryEditor::setTitle(const QString &title) {
  if (title != m_settings.title) {
    m_settings.title = title;
    Q_EMIT settingsChanged();
  }
}

QString RepositoryEditor::defaultText() const {
  return m_settings.properties.defaultText;
}

void RepositoryEditor::setDefaultText(const QString &text) {
  if (text != m_settings.properties.defaultText) {
    m_settings.properties.defaultText = text;
    Q_EMIT settingsChanged();
  }
}

QString RepositoryEditor::dateFormat() const {
  return m_settings.properties.dateFormat;
}

void RepositoryEditor::setDateFormat(const QString &format) {
  if (format != m_settings.properties.dateFormat) {
    m_settings.properties.dateFormat = format;
    Q_EMIT settingsChanged();
  }
}

QString RepositoryEditor::extension() const {
  return m_settings.properties.extension;
}

void RepositoryEditor::setExtension(const QString &extension) {
  if (extension != m_settings.properties.extension) {
    m_settings.properties.extension = extension;
    Q_EMIT settingsChanged();
  }
}

RepositoryEditor::TitleSource RepositoryEditor::titleSource() const {
  return editorSourceOf(m_settings.properties.titleSource);
}

void RepositoryEditor::setTitleSource(TitleSource source) {
  if (source != titleSource()) {
    m_settings.properties.titleSource = titleSourceOf(source);
    Q_EMIT settingsChanged();
  }
}

int RepositoryEditor::binExpiryDays() const {
  return m_settings.properties.binExpiryDays;
}

void RepositoryEditor::setBinExpiryDays(int days) {
  if (days != m_settings.properties.binExpiryDays) {
    m_settings.properties.binExpiryDays = days;
    Q_EMIT settingsChanged();
  }
}

QString RepositoryEditor::uidRegex() const { return m_settings.uidRegex; }

void RepositoryEditor::setUidRegex(const QString &pattern) {
  if (pattern != m_settings.uidRegex) {
    m_settings.uidRegex = pattern;
    Q_EMIT settingsChanged();
  }
}

QString RepositoryEditor::excludedPaths() const {
  return m_settings.excludedPaths.join(u'\n');
}

void RepositoryEditor::setExcludedPaths(const QString &patterns) {
  if (const QStringList lines = linesOf(patterns);
      lines != m_settings.excludedPaths) {
    m_settings.excludedPaths = lines;
    Q_EMIT settingsChanged();
  }
}

QString RepositoryEditor::excludedTags() const {
  return m_settings.excludedTags.join(u'\n');
}

void RepositoryEditor::setExcludedTags(const QString &tags) {
  if (const QStringList lines = linesOf(tags);
      lines != m_settings.excludedTags) {
    m_settings.excludedTags = lines;
    Q_EMIT settingsChanged();
  }
}

void RepositoryEditor::save() {
  if (!m_workspace) {
    return;
  }
  if (!m_loaded) {
    Q_EMIT failed(tr("The settings of the repository did not load, so "
                     "nothing is saved"));
    return;
  }
  RepositorySettings settings = m_settings;
  settings.id = QUuid::fromString(m_repositoryId);
  m_workspace->saveRepository(settings).then(
      this, [this](const std::expected<void, QString> &done) {
        if (!done) {
          Q_EMIT failed(done.error());
          return;
        }
        Q_EMIT saved();
      });
}

void RepositoryEditor::load() {
  const int load = ++m_load;
  m_loaded = false;
  const QUuid id = QUuid::fromString(m_repositoryId);
  if (!m_workspace || id.isNull()) {
    show({});
    return;
  }
  m_workspace->repositorySettings(id).then(
      this,
      [this, load](const std::expected<RepositorySettings, QString> &settings) {
        if (load != m_load) {
          return;
        }
        if (!settings) {
          Q_EMIT failed(settings.error());
          return;
        }
        show(*settings);
      });
}

void RepositoryEditor::show(const RepositorySettings &settings) {
  m_settings = settings;
  m_loaded = true;
  Q_EMIT settingsChanged();
  Q_EMIT loaded();
}
