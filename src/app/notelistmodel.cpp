#include "notelistmodel.h"

#include "filenames.h"
#include "frontmatter.h"
#include "notestore.h"

#include <QDesktopServices>
#include <QLocale>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

FrontmatterChange flagChange(const QString &key, bool value) {
  return {.key = key, .value = value ? u"true"_s : u"false"_s};
}

} // namespace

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

int NoteListModel::selectionCount() const {
  return static_cast<int>(m_selected.size());
}

QStringList NoteListModel::selectedPaths() const {
  QStringList paths;
  paths.reserve(m_selected.size());
  for (const Row &row : m_rows) {
    if (m_selected.contains(row.path)) {
      paths.append(row.path);
    }
  }
  return paths;
}

bool NoteListModel::selectionHasNote() const {
  return !selectedNotes().isEmpty();
}

bool NoteListModel::selectionPinned() const {
  const QList<const Row *> notes = selectedNotes();
  return !notes.isEmpty() &&
         std::ranges::all_of(notes, [](const Row *row) { return row->pinned; });
}

bool NoteListModel::selectionBookmarked() const {
  const QList<const Row *> notes = selectedNotes();
  return !notes.isEmpty() && std::ranges::all_of(notes, [](const Row *row) {
    return row->bookmarked;
  });
}

void NoteListModel::toggleSelected(int row) {
  if (row < 0 || row >= m_rows.size()) {
    return;
  }
  const QString &path = m_rows.at(row).path;
  if (!m_selected.remove(path)) {
    m_selected.insert(path);
  }
  Q_EMIT dataChanged(index(row), index(row), {SelectedRole});
  Q_EMIT selectionChanged();
}

void NoteListModel::clearSelection() {
  if (m_selected.isEmpty()) {
    return;
  }
  m_selected.clear();
  Q_EMIT dataChanged(index(0), index(rowCount() - 1), {SelectedRole});
  Q_EMIT selectionChanged();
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

QString NoteListModel::pathAt(int row) const {
  return row >= 0 && row < m_rows.size() ? m_rows.at(row).path : QString();
}

int NoteListModel::rowOf(const QString &path) const {
  const auto found = std::ranges::find(m_rows, path, &Row::path);
  return found == m_rows.cend() ? -1
                                : static_cast<int>(found - m_rows.cbegin());
}

QString NoteListModel::editableNameAt(int row) const {
  if (row < 0 || row >= m_rows.size()) {
    return {};
  }
  const Row &item = m_rows.at(row);
  return item.kind == Kind::Note ? FileNames::stemOf(item.name).toString()
                                 : item.name;
}

void NoteListModel::refresh() {
  if (m_workspace) {
    m_workspace->refresh();
  }
}

QString NoteListModel::newNoteFileName(const QString &title) const {
  if (!m_workspace) {
    return {};
  }
  FileNames names(m_names);
  return names.takeFileName(m_workspace->newNoteName(title));
}

void NoteListModel::createNote(const QString &title) {
  if (m_workspace) {
    m_workspace->createNote(title);
  }
}

void NoteListModel::createFleetingNote() {
  if (m_workspace) {
    m_workspace->createFleetingNote();
  }
}

void NoteListModel::makeFolder(const QString &name) {
  if (m_workspace) {
    m_workspace->makeFolder(name);
  }
}

void NoteListModel::rename(const QString &path, const QString &newName) {
  if (m_workspace) {
    m_workspace->rename({.path = path, .newName = newName});
  }
}

void NoteListModel::moveToBin(const QStringList &paths) {
  if (m_workspace && !paths.isEmpty()) {
    m_workspace->moveToBin(paths);
  }
}

void NoteListModel::setPinned(const QStringList &paths, bool pinned) {
  const QStringList notes = notePathsIn(paths);
  if (m_workspace && !notes.isEmpty()) {
    m_workspace->changeFrontmatter(notes, flagChange(u"pin"_s, pinned));
  }
}

void NoteListModel::setBookmarked(const QStringList &paths, bool bookmarked) {
  const QStringList notes = notePathsIn(paths);
  if (m_workspace && !notes.isEmpty()) {
    m_workspace->changeFrontmatter(notes,
                                   flagChange(u"bookmark"_s, bookmarked));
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
  case SelectedRole:
    return m_selected.contains(row.path);
  default:
    return {};
  }
}

QHash<int, QByteArray> NoteListModel::roleNames() const {
  return {{KindRole, "kind"},        {PathRole, "path"},
          {NameRole, "name"},        {TitleRole, "title"},
          {PreviewRole, "preview"},  {DateRole, "date"},
          {PinnedRole, "pinned"},    {BookmarkedRole, "bookmarked"},
          {SelectedRole, "selected"}};
}

void NoteListModel::load() {
  const int load = ++m_load;
  if (!m_workspace || !m_configuration ||
      m_workspace->repositoryId().isEmpty()) {
    show({});
    return;
  }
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
  m_names.clear();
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
  const bool showsFiles = m_configuration && m_configuration->showsOtherFiles();
  for (const FolderEntry &file : content.files) {
    m_names.append(file.name);
    if (showsFiles) {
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
  const qsizetype selected = m_selected.size();
  QSet<QString> paths;
  for (const Row &row : std::as_const(m_rows)) {
    if (row.kind != Kind::File) {
      m_names.append(row.name);
    }
    paths.insert(row.path);
  }
  m_selected.intersect(paths);
  endResetModel();
  if (m_selected.size() != selected) {
    Q_EMIT selectionChanged();
  }
}

QList<const NoteListModel::Row *> NoteListModel::selectedNotes() const {
  QList<const Row *> notes;
  for (const Row &row : m_rows) {
    if (row.kind == Kind::Note && m_selected.contains(row.path)) {
      notes.append(&row);
    }
  }
  return notes;
}

QStringList NoteListModel::notePathsIn(const QStringList &paths) const {
  QStringList notes;
  for (const Row &row : m_rows) {
    if (row.kind == Kind::Note && paths.contains(row.path)) {
      notes.append(row.path);
    }
  }
  return notes;
}
