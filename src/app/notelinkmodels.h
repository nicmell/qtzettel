#pragma once

#include "noteindex.h"
#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QFuture>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>

// Notes of the open repository that the sidebar lists, each by its title.
class NoteLinkModel : public QAbstractListModel {
  Q_OBJECT
  QML_ANONYMOUS
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)

public:
  enum Role {
    PathRole = Qt::UserRole + 1,
    TitleRole,
  };

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] int count() const;

  Q_INVOKABLE void open(int row);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void countChanged();
  void failed(const QString &message);

protected:
  explicit NoteLinkModel(QObject *parent);

  [[nodiscard]] virtual QFuture<std::expected<QList<IndexedNote>, QString>>
  fetch(Workspace &workspace) = 0;

private:
  void load();

  QPointer<Workspace> m_workspace;
  QList<IndexedNote> m_notes;
  // The number of the last load. An answer to an older load is dropped.
  int m_load = 0;
};

// REPO-06: the notes that the user opened last, from the local state.
class RecentNotesModel : public NoteLinkModel {
  Q_OBJECT
  QML_ELEMENT

public:
  static constexpr int shownNotes = 5;

  explicit RecentNotesModel(QObject *parent = nullptr);

protected:
  QFuture<std::expected<QList<IndexedNote>, QString>>
  fetch(Workspace &workspace) override;
};

// Q-14: the notes with `bookmark: true` or `star: true`.
class BookmarkModel : public NoteLinkModel {
  Q_OBJECT
  QML_ELEMENT

public:
  explicit BookmarkModel(QObject *parent = nullptr);

protected:
  QFuture<std::expected<QList<IndexedNote>, QString>>
  fetch(Workspace &workspace) override;
};

// LINK-14 and NAV-30: the other notes with a link to the open note.
class BacklinkModel : public NoteLinkModel {
  Q_OBJECT
  QML_ELEMENT

public:
  explicit BacklinkModel(QObject *parent = nullptr);

protected:
  QFuture<std::expected<QList<IndexedNote>, QString>>
  fetch(Workspace &workspace) override;
};
