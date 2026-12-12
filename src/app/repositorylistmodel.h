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

// REPO-05: the repositories of a workspace, in their order, and the actions
// on them.
class RepositoryListModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  // False for the switcher, which leaves out the hidden repositories.
  Q_PROPERTY(bool includesHidden READ includesHidden WRITE setIncludesHidden
                 NOTIFY includesHiddenChanged FINAL)

public:
  enum Role {
    IdRole = Qt::UserRole + 1,
    TitleRole,
    HiddenRole,
    // The open repository.
    CurrentRole,
  };

  explicit RepositoryListModel(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] bool includesHidden() const;
  void setIncludesHidden(bool included);

  // Opens the repository of `row`.
  Q_INVOKABLE void open(int row);
  Q_INVOKABLE void setHidden(int row, bool hidden);
  Q_INVOKABLE void moveUp(int row);
  Q_INVOKABLE void moveDown(int row);
  // REPO-02
  Q_INVOKABLE void createAtOnce();
  // D2: shows the folder of the repository in the file manager.
  Q_INVOKABLE void showFolder(int row);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void includesHiddenChanged();
  void failed(const QString &message);

private:
  void load();
  [[nodiscard]] bool isRow(int row) const;

  QPointer<Workspace> m_workspace;
  bool m_includesHidden = true;
  QList<Repository> m_repositories;
};
