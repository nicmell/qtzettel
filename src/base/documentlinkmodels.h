#pragma once

#include "documentindex.h"
#include "workspacemodel.h"

#include <QByteArray>
#include <QFuture>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>

// Documents of the open repository that a list shows, each by its title.
class DocumentLinkModel : public WorkspaceModel {
  Q_OBJECT
  QML_ANONYMOUS
  Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)

public:
  enum Role {
    PathRole = Qt::UserRole + 1,
    TitleRole,
  };

  [[nodiscard]] int count() const;

  Q_INVOKABLE void open(int row);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void countChanged();
  void failed(const QString &message);

protected:
  explicit DocumentLinkModel(QObject *parent);

  [[nodiscard]] virtual QFuture<std::expected<QList<IndexedDocument>, QString>>
  fetch(Workspace &workspace) = 0;

private:
  void load() override;

  QList<IndexedDocument> m_notes;
};

// REPO-06: the notes that the user opened last, from the local state.
class RecentNotesModel : public DocumentLinkModel {
  Q_OBJECT
  QML_ELEMENT

public:
  static constexpr int shownNotes = 5;

  explicit RecentNotesModel(QObject *parent = nullptr);

protected:
  QFuture<std::expected<QList<IndexedDocument>, QString>>
  fetch(Workspace &workspace) override;
};

// Q-14: the notes with `bookmark: true` or `star: true`.
class BookmarkModel : public DocumentLinkModel {
  Q_OBJECT
  QML_ELEMENT

public:
  explicit BookmarkModel(QObject *parent = nullptr);

protected:
  QFuture<std::expected<QList<IndexedDocument>, QString>>
  fetch(Workspace &workspace) override;
};

// LINK-14 and NAV-30: the other notes with a link to the open note.
class BacklinkModel : public DocumentLinkModel {
  Q_OBJECT
  QML_ELEMENT

public:
  explicit BacklinkModel(QObject *parent = nullptr);

protected:
  QFuture<std::expected<QList<IndexedDocument>, QString>>
  fetch(Workspace &workspace) override;
};
