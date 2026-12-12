#pragma once

#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QModelIndex>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUuid>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// NAV-04 and NAV-14: the folders of one repository that notes and folders of
// the open repository can go to. It leaves out the folders that go and the
// folders inside them: a copy of a folder into itself fills the disk before
// it fails.
class DestinationModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(QString repositoryId READ repositoryId WRITE setRepositoryId NOTIFY
                 repositoryIdChanged FINAL)
  Q_PROPERTY(
      QStringList paths READ paths WRITE setPaths NOTIFY pathsChanged FINAL)

public:
  enum Role {
    PathRole = Qt::UserRole + 1,
    NameRole,
    DepthRole,
  };

  explicit DestinationModel(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  // The repository of the folders. Empty: the open repository.
  [[nodiscard]] QString repositoryId() const;
  void setRepositoryId(const QString &id);
  // The notes and folders that go, in the open repository.
  [[nodiscard]] QStringList paths() const;
  void setPaths(const QStringList &paths);

  Q_INVOKABLE [[nodiscard]] QString folderAt(int row) const;
  // Refuses a folder inside the paths that go.
  Q_INVOKABLE void copyTo(const QString &folder);
  Q_INVOKABLE void moveTo(const QString &folder);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void repositoryIdChanged();
  void pathsChanged();
  void failed(const QString &message);

private:
  [[nodiscard]] QUuid target() const;
  void load();
  void clearRows();
  void send(const QString &folder, Transfer::Mode mode);

  QPointer<Workspace> m_workspace;
  QString m_repositoryId;
  QStringList m_paths;
  QStringList m_folders;
  QUuid m_foldersRepository;
  // The number of the last load. An answer to an older load is dropped.
  int m_load = 0;
};
