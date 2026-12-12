#include "notelinkmodels.h"

NoteLinkModel::NoteLinkModel(QObject *parent) : QAbstractListModel(parent) {}

Workspace *NoteLinkModel::workspace() const { return m_workspace; }

void NoteLinkModel::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::repositoryChanged, this,
            &NoteLinkModel::load);
    connect(m_workspace, &Workspace::notesChanged, this, &NoteLinkModel::load);
    connect(m_workspace, &Workspace::noteChanged, this, &NoteLinkModel::load);
  }
  Q_EMIT workspaceChanged();
  load();
}

int NoteLinkModel::count() const { return static_cast<int>(m_notes.size()); }

void NoteLinkModel::open(int row) {
  if (m_workspace && row >= 0 && row < m_notes.size()) {
    m_workspace->setNotePath(m_notes.at(row).path);
  }
}

int NoteLinkModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_notes.size());
}

QVariant NoteLinkModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const IndexedNote &note = m_notes.at(index.row());
  switch (role) {
  case PathRole:
    return note.path;
  case Qt::DisplayRole:
  case TitleRole:
    return note.title;
  default:
    return {};
  }
}

QHash<int, QByteArray> NoteLinkModel::roleNames() const {
  return {{PathRole, "path"}, {TitleRole, "title"}};
}

void NoteLinkModel::load() {
  const int load = ++m_load;
  if (!m_workspace || m_workspace->repositoryId().isEmpty()) {
    beginResetModel();
    m_notes.clear();
    endResetModel();
    return;
  }
  fetch(*m_workspace)
      .then(this, [this, load](
                      const std::expected<QList<IndexedNote>, QString> &notes) {
        if (load != m_load) {
          return;
        }
        beginResetModel();
        m_notes = notes.value_or(QList<IndexedNote>());
        endResetModel();
        Q_EMIT countChanged();
        if (!notes) {
          Q_EMIT failed(notes.error());
        }
      });
}

RecentNotesModel::RecentNotesModel(QObject *parent) : NoteLinkModel(parent) {}

QFuture<std::expected<QList<IndexedNote>, QString>>
RecentNotesModel::fetch(Workspace &workspace) {
  return workspace.recentNotes(shownNotes);
}

BookmarkModel::BookmarkModel(QObject *parent) : NoteLinkModel(parent) {}

QFuture<std::expected<QList<IndexedNote>, QString>>
BookmarkModel::fetch(Workspace &workspace) {
  return workspace.bookmarkedNotes();
}

BacklinkModel::BacklinkModel(QObject *parent) : NoteLinkModel(parent) {}

QFuture<std::expected<QList<IndexedNote>, QString>>
BacklinkModel::fetch(Workspace &workspace) {
  return workspace.backlinks(workspace.notePath());
}
