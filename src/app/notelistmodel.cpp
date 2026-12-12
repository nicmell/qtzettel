#include "notelistmodel.h"

#include <QDesktopServices>
#include <QLocale>

using namespace Qt::StringLiterals;

NoteListModel::NoteListModel(QObject *parent) : QAbstractListModel(parent) {}

Workspace *NoteListModel::workspace() const { return m_workspace; }

void NoteListModel::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::repositoryChanged, this,
            &NoteListModel::load);
    connect(m_workspace, &Workspace::folderChanged, this, &NoteListModel::load);
    connect(m_workspace, &Workspace::notesChanged, this, &NoteListModel::load);
  }
  Q_EMIT workspaceChanged();
  load();
}

AppConfiguration *NoteListModel::configuration() const {
  return m_configuration;
}

void NoteListModel::setConfiguration(AppConfiguration *configuration) {
  if (configuration == m_configuration) {
    return;
  }
  if (m_configuration) {
    disconnect(m_configuration, nullptr, this, nullptr);
  }
  m_configuration = configuration;
  if (m_configuration) {
    connect(m_configuration, &AppConfiguration::sortChanged, this,
            &NoteListModel::load);
    connect(m_configuration, &AppConfiguration::showsOtherFilesChanged, this,
            &NoteListModel::load);
  }
  Q_EMIT configurationChanged();
  load();
}

void NoteListModel::open(int row) {
  if (!m_workspace || row < 0 || row >= m_rows.size()) {
    return;
  }
  const Row &item = m_rows.at(row);
  switch (item.kind) {
  case Kind::Folder:
    m_workspace->setFolder(item.path);
    return;
  case Kind::Note:
    m_workspace->setNotePath(item.path);
    return;
  case Kind::File:
    if (!QDesktopServices::openUrl(m_workspace->fileUrl(item.path))) {
      Q_EMIT failed(tr("No app opens %1").arg(item.name));
    }
    return;
  }
}

void NoteListModel::refresh() {
  if (m_workspace) {
    m_workspace->refresh();
  }
}

int NoteListModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant NoteListModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const Row &row = m_rows.at(index.row());
  switch (role) {
  case KindRole:
    return QVariant::fromValue(row.kind);
  case PathRole:
    return row.path;
  case NameRole:
    return row.name;
  case Qt::DisplayRole:
  case TitleRole:
    return row.title;
  case PreviewRole:
    return row.preview;
  case DateRole:
    // NOTE-15 in version 1: no setting.
    return row.modified.isValid()
               ? QLocale().toString(row.modified, u"d MMM yyyy")
               : QString();
  case PinnedRole:
    return row.pinned;
  case BookmarkedRole:
    return row.bookmarked;
  default:
    return {};
  }
}

QHash<int, QByteArray> NoteListModel::roleNames() const {
  return {{KindRole, "kind"},       {PathRole, "path"},
          {NameRole, "name"},       {TitleRole, "title"},
          {PreviewRole, "preview"}, {DateRole, "date"},
          {PinnedRole, "pinned"},   {BookmarkedRole, "bookmarked"}};
}

void NoteListModel::load() {
  if (!m_workspace || !m_configuration ||
      m_workspace->repositoryId().isEmpty()) {
    return;
  }
  const int load = ++m_load;
  m_workspace->listFolder(m_workspace->folder(), m_configuration->noteOrder())
      .then(this,
            [this, load](const std::expected<FolderContent, QString> &content) {
              if (load != m_load) {
                return;
              }
              if (!content) {
                show({});
                Q_EMIT failed(content.error());
                return;
              }
              show(*content);
            });
}

void NoteListModel::show(const FolderContent &content) {
  beginResetModel();
  m_rows.clear();
  for (const FolderEntry &folder : content.folders) {
    m_rows.append({.kind = Kind::Folder,
                   .path = folder.path,
                   .name = folder.name,
                   .title = folder.name,
                   .preview = {},
                   .modified = {},
                   .pinned = false,
                   .bookmarked = false});
  }
  for (const IndexedNote &note : content.notes) {
    m_rows.append({.kind = Kind::Note,
                   .path = note.path,
                   .name = note.fileName,
                   .title = note.title,
                   .preview = note.preview,
                   .modified = note.modified,
                   .pinned = note.pinned,
                   .bookmarked = note.bookmarked});
  }
  if (m_configuration && m_configuration->showsOtherFiles()) {
    for (const FolderEntry &file : content.files) {
      m_rows.append({.kind = Kind::File,
                     .path = file.path,
                     .name = file.name,
                     .title = file.name,
                     .preview = {},
                     .modified = file.modified,
                     .pinned = false,
                     .bookmarked = false});
    }
  }
  endResetModel();
}
