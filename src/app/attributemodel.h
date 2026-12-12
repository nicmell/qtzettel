#pragma once

#include "appconfiguration.h"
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

// NAV-24: the tags of the open repository with their counts, its authors, and
// the values of each key that the configuration adds, in groups.
class AttributeModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)

public:
  enum Role {
    GroupRole = Qt::UserRole + 1,
    NameRole,
    // The notes with the tag, or -1 for another attribute.
    CountRole,
    // True for the first row of its group.
    FirstInGroupRole,
  };

  explicit AttributeModel(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);

  // Asks the workspace for a search of the value of `row`.
  Q_INVOKABLE void search(int row);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void configurationChanged();
  void failed(const QString &message);

private:
  struct Row {
    QString group;
    AttributeValue value;
    int count = -1;
  };

  void load();
  void show(const AttributeContent &content);

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  QList<Row> m_rows;
  // The number of the last load. An answer to an older load is dropped.
  int m_load = 0;
};
