#pragma once

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QUrl>

#include <expected>

// The configuration of a repository in .qtzettel/config, which sync carries to
// the other devices (REPO-13, REPO-20). Each line of the file has the form
// `key = value`.
class RepositoryConfig {
  Q_DECLARE_TR_FUNCTIONS(RepositoryConfig)

public:
  // The configuration of the repository at `root`. With no file, the
  // configuration is empty.
  static std::expected<RepositoryConfig, QString> load(const QUrl &root);
  static RepositoryConfig parse(QStringView text);

  // Reads the file again, and changes only the lines of the keys whose setters
  // ran. Each other line, and each change from outside, stays. Refuses a file
  // that is not valid UTF-8.
  std::expected<void, QString> save(const QUrl &root);
  [[nodiscard]] QString text() const;

  [[nodiscard]] QString uidRegex() const;
  std::expected<void, QString> setUidRegex(const QString &pattern);
  // It has no effect on desktop.
  [[nodiscard]] QString mount() const;
  std::expected<void, QString> setMount(const QString &mount);
  [[nodiscard]] QStringList excludedPaths() const;
  std::expected<void, QString> setExcludedPaths(const QStringList &patterns);
  [[nodiscard]] QStringList excludedTags() const;
  std::expected<void, QString> setExcludedTags(const QStringList &tags);

  // REPO-17: true when a pattern of excluded_paths matches `path`, relative to
  // the root of the repository.
  [[nodiscard]] bool isExcluded(QStringView path) const;
  // REPO-19, with no regard to letter case.
  [[nodiscard]] bool isExcludedTag(QStringView tag) const;
  // REPO-14: the match of uid_regex in `fileName`. Empty with no match, and for
  // a uid_regex that does not compile.
  [[nodiscard]] QString noteId(QStringView fileName) const;

private:
  void setLine(QStringView key, const QString &value);

  QStringList m_lines;
  bool m_validUtf8 = true;
  // The new value of each key whose setter ran, as its line holds it.
  QMap<QString, QString> m_changes;
  QString m_mount;
  QRegularExpression m_uidRegex;
  QStringList m_excludedPaths;
  QList<QRegularExpression> m_pathPatterns;
  QStringList m_excludedTags;
};
