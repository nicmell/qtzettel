#pragma once

#include "snippetstore.h"
#include "workspacemodel.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// SNIP-03: the text snippets, which the snippets page adds, edits and
// deletes. Each change saves them, after a load of them succeeded.
class SnippetModel : public WorkspaceModel {
  Q_OBJECT
  QML_ELEMENT

public:
  enum Role {
    NameRole = Qt::UserRole + 1,
    ExpansionRole,
  };

  explicit SnippetModel(QObject *parent = nullptr);

  Q_INVOKABLE void add(const QString &name, const QString &expansion);
  Q_INVOKABLE void change(int row, const QString &name,
                          const QString &expansion);
  Q_INVOKABLE void remove(int row);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void failed(const QString &message);

private:
  void load() override;
  void save();

  // Refuses a change, which would write the snippets that it holds over the
  // file.
  [[nodiscard]] bool refusesChanges();

  QList<Snippet> m_snippets;
  bool m_loaded = false;
};
