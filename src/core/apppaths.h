#pragma once

#include <QString>
#include <QUrl>
#include <QUuid>

// The folders and files of the data of the app under one base folder. Each
// static function gives a path relative to that folder.
class AppPaths {
public:
  explicit AppPaths(const QString &base);

  [[nodiscard]] QUrl baseUrl() const;

  static QString repository(QUuid id);
  static QString repositoryList();
  static QString index(QUuid repository);
  static QString state(QUuid repository);
  static QString trash(QUuid repository);
  static QString keys();
  static QString snippets();
  // D20: where libgit2 reads the known hosts with the data folder as its
  // home.
  static QString knownHosts();
  static QString log(QUuid repository);
  // The log before the last one.
  static QString oldLog(QUuid repository);

private:
  QUrl m_baseUrl;
};
