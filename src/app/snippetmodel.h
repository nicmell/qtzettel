#pragma once

#include "snippetstore.h"
#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// SNIP-03: the text snippets, which the snippets page adds, edits and
// deletes. Each change saves them, after a load of them succeeded.
class SnippetModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)

public:
  enum Role {
    NameRole = Qt::UserRole + 1,
    ExpansionRole,
  };

  explicit SnippetModel(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);

  Q_INVOKABLE void add(const QString &name, const QString &expansion);
  Q_INVOKABLE void change(int row, const QString &name,
                          const QString &expansion);
  Q_INVOKABLE void remove(int row);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void failed(const QString &message);

private:
  void load();
  void save();

  // Refuses a change, which would write the snippets that it holds over the
  // file.
  [[nodiscard]] bool refusesChanges();

  QPointer<Workspace> m_workspace;
  QList<Snippet> m_snippets;
  bool m_loaded = false;
};
