#pragma once

#include "githubclient.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

// GH-03: the repositories of the GitHub account whose full name holds the
// filter.
class GitHubRepositoryModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("GitHubController makes the list")
  Q_PROPERTY(
      QString filter READ filter WRITE setFilter NOTIFY filterChanged FINAL)
  Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)

public:
  enum Role {
    FullNameRole = Qt::UserRole + 1,
    PrivateRole,
  };

  explicit GitHubRepositoryModel(QObject *parent = nullptr);

  [[nodiscard]] QString filter() const;
  void setFilter(const QString &filter);
  [[nodiscard]] int count() const;

  void setRepositories(const QList<GitHubRepository> &repositories);
  // The repository of the shown row `row`.
  [[nodiscard]] std::optional<GitHubRepository> at(int row) const;

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void filterChanged();
  void countChanged();

private:
  void show();

  QList<GitHubRepository> m_repositories;
  QString m_filter;
  // The shown repositories, as indexes of m_repositories.
  QList<qsizetype> m_shown;
};
