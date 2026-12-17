#pragma once

#include "repository.h"
#include "workspace.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

// The enums of the core, such as `RepositoryEnums.TitleSource.Default`.
namespace repository_enums_foreign {
Q_NAMESPACE
QML_FOREIGN_NAMESPACE(repository_enums)
QML_NAMED_ELEMENT(RepositoryEnums)
} // namespace repository_enums_foreign

// The form of a repository: its title and properties, and the keys of REPO-13
// in its configuration, which only the save writes.
class RepositoryEditor : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(QString repositoryId READ repositoryId WRITE setRepositoryId NOTIFY
                 repositoryIdChanged FINAL)
  Q_PROPERTY(
      QString title READ title WRITE setTitle NOTIFY settingsChanged FINAL)
  Q_PROPERTY(QString defaultText READ defaultText WRITE setDefaultText NOTIFY
                 settingsChanged FINAL)
  Q_PROPERTY(QString dateFormat READ dateFormat WRITE setDateFormat NOTIFY
                 settingsChanged FINAL)
  Q_PROPERTY(QString extension READ extension WRITE setExtension NOTIFY
                 settingsChanged FINAL)
  Q_PROPERTY(repository_enums::TitleSource titleSource READ titleSource WRITE
                 setTitleSource NOTIFY settingsChanged FINAL)
  Q_PROPERTY(int binExpiryDays READ binExpiryDays WRITE setBinExpiryDays NOTIFY
                 settingsChanged FINAL)
  Q_PROPERTY(QString uidRegex READ uidRegex WRITE setUidRegex NOTIFY
                 settingsChanged FINAL)
  Q_PROPERTY(QString excludedPaths READ excludedPaths WRITE setExcludedPaths
                 NOTIFY settingsChanged FINAL)
  Q_PROPERTY(QString excludedTags READ excludedTags WRITE setExcludedTags NOTIFY
                 settingsChanged FINAL)

public:
  explicit RepositoryEditor(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  // Empty for a new repository. A new ID reads the settings of that
  // repository.
  [[nodiscard]] QString repositoryId() const;
  void setRepositoryId(const QString &id);

  [[nodiscard]] QString title() const;
  void setTitle(const QString &title);
  [[nodiscard]] QString defaultText() const;
  void setDefaultText(const QString &text);
  [[nodiscard]] QString dateFormat() const;
  void setDateFormat(const QString &format);
  [[nodiscard]] QString extension() const;
  void setExtension(const QString &extension);
  [[nodiscard]] TitleSource titleSource() const;
  void setTitleSource(TitleSource source);
  [[nodiscard]] int binExpiryDays() const;
  void setBinExpiryDays(int days);
  [[nodiscard]] QString uidRegex() const;
  void setUidRegex(const QString &pattern);
  // One pattern on each line.
  [[nodiscard]] QString excludedPaths() const;
  void setExcludedPaths(const QString &patterns);
  // One tag on each line.
  [[nodiscard]] QString excludedTags() const;
  void setExcludedTags(const QString &tags);

  // Edits the repository of repositoryId(), or makes a new one when it is
  // empty. Refuses a save before the settings have loaded.
  Q_INVOKABLE void save();

Q_SIGNALS:
  void workspaceChanged();
  void repositoryIdChanged();
  void settingsChanged();
  // The settings of the repository, or the defaults of a new one, are ready.
  void loaded();
  void saved();
  void failed(const QString &message);

private:
  void load();
  void show(const RepositorySettings &settings);

  QPointer<Workspace> m_workspace;
  QString m_repositoryId;
  RepositorySettings m_settings;
  // True when the settings of repositoryId() have loaded.
  bool m_loaded = false;
  // The number of the last load. An answer to an older load is dropped.
  int m_load = 0;
};
