#pragma once

#include "repository.h"
#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QPointer>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// The repositories of a workspace, in their order.
class RepositoryListModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)

public:
  enum Role {
    IdRole = Qt::UserRole + 1,
    TitleRole,
    HiddenRole,
  };

  explicit RepositoryListModel(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();

private:
  void load();

  QPointer<Workspace> m_workspace;
  QList<Repository> m_repositories;
};
