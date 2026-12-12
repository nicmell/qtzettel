#pragma once

#include <QCoreApplication>
#include <QJsonObject>
#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QUrl>

#include <expected>

// The configuration of a repository in .qtzettel/config.json, which sync
// carries to the other devices (REPO-13, REPO-20).
class RepositoryConfig {
  Q_DECLARE_TR_FUNCTIONS(RepositoryConfig)

public:
  RepositoryConfig() = default;

  // The configuration of the repository at `root`. With no file, or with a
  // file of white space, the configuration is empty. A value of another type
  // reads as empty. Refuses a file that does not hold a JSON object.
  static std::expected<RepositoryConfig, QString> load(const QUrl &root);
  // The path of the file in the repository.
  static QString filePath();

  // Reads the file again, and changes only the keys whose setters ran. Each
  // other key, and each change from outside, stays. Refuses a file that does
  // not hold a JSON object.
  std::expected<void, QString> save(const QUrl &root);

  [[nodiscard]] QString uidRegex() const;
  void setUidRegex(const QString &pattern);
  // It has no effect on desktop.
  [[nodiscard]] QString mount() const;
  void setMount(const QString &mount);
  [[nodiscard]] QStringList excludedPaths() const;
  void setExcludedPaths(const QStringList &patterns);
  [[nodiscard]] QStringList excludedTags() const;
  void setExcludedTags(const QStringList &tags);

  // REPO-17: true when a pattern of excluded_paths matches `path`, relative to
  // the root of the repository, or a folder that holds it.
  [[nodiscard]] bool isExcluded(QStringView path) const;
  // REPO-19, with no regard to letter case and Unicode form.
  [[nodiscard]] bool isExcludedTag(QStringView tag) const;
  // REPO-14: the match of uid_regex in `fileName`. Empty with no match, and for
  // a uid_regex that does not compile.
  [[nodiscard]] QString noteId(QStringView fileName) const;

private:
  explicit RepositoryConfig(const QJsonObject &object);

  // The new value of each key whose setter ran.
  QJsonObject m_changes;
  QString m_mount;
  QRegularExpression m_uidRegex;
  QStringList m_excludedPaths;
  QList<QRegularExpression> m_pathPatterns;
  QStringList m_excludedTags;
  QSet<QString> m_excludedTagKeys;
};
