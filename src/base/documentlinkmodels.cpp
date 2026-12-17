#include "documentlinkmodels.h"

DocumentLinkModel::DocumentLinkModel(QObject *parent)
    : WorkspaceModel(parent,
                     Reload::Repository | Reload::Notes | Reload::Note) {}

int DocumentLinkModel::count() const {
  return static_cast<int>(m_notes.size());
}

void DocumentLinkModel::open(int row) {
  if (workspace() != nullptr && row >= 0 && row < m_notes.size()) {
    workspace()->setDocumentPath(m_notes.at(row).path);
  }
}

int DocumentLinkModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_notes.size());
}

QVariant DocumentLinkModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const IndexedDocument &note = m_notes.at(index.row());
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

QHash<int, QByteArray> DocumentLinkModel::roleNames() const {
  return {{PathRole, "path"}, {TitleRole, "title"}};
}

void DocumentLinkModel::load() {
  const int load = startLoad();
  if (workspace() == nullptr || workspace()->repositoryId().isEmpty()) {
    beginResetModel();
    m_notes.clear();
    endResetModel();
    return;
  }
  fetch(*workspace())
      .then(this,
            [this, load](
                const std::expected<QList<IndexedDocument>, QString> &notes) {
              if (!isLatest(load)) {
                return;
              }
              QList<IndexedDocument> documents =
                  notes.value_or(QList<IndexedDocument>());
              if (keepsRows(load)) {
                updateRows(m_notes, documents,
                           [](const IndexedDocument &document) {
                             return document.path;
                           });
              } else {
                beginResetModel();
                m_notes = std::move(documents);
                endResetModel();
              }
              Q_EMIT countChanged();
              if (!notes) {
                Q_EMIT failed(notes.error());
              }
            });
}

RecentNotesModel::RecentNotesModel(QObject *parent)
    : DocumentLinkModel(parent) {}

QFuture<std::expected<QList<IndexedDocument>, QString>>
RecentNotesModel::fetch(Workspace &workspace) {
  return workspace.recentNotes(shownNotes);
}

BookmarkModel::BookmarkModel(QObject *parent) : DocumentLinkModel(parent) {}

QFuture<std::expected<QList<IndexedDocument>, QString>>
BookmarkModel::fetch(Workspace &workspace) {
  return workspace.bookmarkedNotes();
}

BacklinkModel::BacklinkModel(QObject *parent) : DocumentLinkModel(parent) {}

QFuture<std::expected<QList<IndexedDocument>, QString>>
BacklinkModel::fetch(Workspace &workspace) {
  return workspace.backlinks(workspace.documentPath());
}
