#pragma once

#include "notemetadata.h"
#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QPointer>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// NAV-27: the headings of the open note of a workspace. NAV-28: a code block
// holds none.
class OutlineModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)

public:
  enum Role {
    TitleRole = Qt::UserRole + 1,
    // 1 to 6.
    LevelRole,
    // The 0-based line of the heading in the note.
    LineRole,
  };

  explicit OutlineModel(QObject *parent = nullptr);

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
  QList<NoteHeading> m_headings;
};
