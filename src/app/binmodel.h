#pragma once

#include "recyclebin.h"
#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// The items of the recycle bin of the open repository, the last deleted first.
class BinModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)

public:
  enum Role {
    IdRole = Qt::UserRole + 1,
    PathRole,
    NameRole,
    // Its folder and the date of its delete, as one line.
    DetailRole,
  };

  explicit BinModel(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);

  // BIN-03: moves the item back to its folder.
  Q_INVOKABLE void restore(const QString &id);
  Q_INVOKABLE void deleteForever(const QString &id);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void failed(const QString &message);

private:
  void load();

  QPointer<Workspace> m_workspace;
  QList<BinItem> m_items;
  // The number of the last load. An answer to an older load is dropped.
  int m_load = 0;
};
