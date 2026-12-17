#include "notelistmodel.h"

#include "filenames.h"
#include "filestore.h"

#include <QDesktopServices>
#include <QLocale>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

NoteListModel::NoteListModel(QObject *parent)
    : WorkspaceModel(parent,
                     Reload::Repository | Reload::Folder | Reload::Notes) {}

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

FormatViews *NoteListModel::formats() const { return m_formats; }

void NoteListModel::setFormats(FormatViews *formats) {
  if (formats == m_formats) {
    return;
  }
  m_formats = formats;
  Q_EMIT formatsChanged();
  if (!m_rows.isEmpty()) {
    Q_EMIT dataChanged(index(0), index(rowCount() - 1), {FormatIconRole});
  }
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
  if (workspace() == nullptr || row < 0 || row >= m_rows.size()) {
    return;
  }
  const Row &item = m_rows.at(row);
  switch (item.kind) {
  case Kind::Folder:
    workspace()->setFolder(item.path);
    return;
  case Kind::Document:
    if (m_formats && !m_formats->viewOf(item.format).view.isEmpty()) {
      workspace()->setDocumentPath(item.path);
      return;
    }
    break;
  case Kind::File:
    break;
  }
  if (!QDesktopServices::openUrl(workspace()->fileUrl(item.path))) {
    Q_EMIT failed(tr("No app opens %1").arg(item.name));
  }
}

QString NoteListModel::pathAt(int row) const {
  return row >= 0 && row < m_rows.size() ? m_rows.at(row).path : QString();
}

bool NoteListModel::isFolderAt(int row) const {
  return row >= 0 && row < m_rows.size() && m_rows.at(row).kind == Kind::Folder;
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
  return item.kind == Kind::Document ? FileNames::stemOf(item.name).toString()
                                     : item.name;
}

void NoteListModel::refresh() {
  if (workspace() != nullptr) {
    workspace()->refresh();
  }
}

QString NoteListModel::noteFormatId() const {
  const DocumentFormat *format =
      workspace() != nullptr ? workspace()->formats().noteFormat() : nullptr;
  return format != nullptr ? format->id() : QString();
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QString NoteListModel::newDocumentFileName(const QString &formatId,
                                           const QString &title) const {
  if (workspace() == nullptr) {
    return {};
  }
  FileNames names(m_names);
  return names.takeFileName(workspace()->newFileName(formatId, title));
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void NoteListModel::createDocument(const QString &formatId,
                                   const QString &title) {
  if (workspace() != nullptr) {
    workspace()->createDocument({.formatId = formatId,
                                 .folder = workspace()->folder(),
                                 .title = title});
  }
}

void NoteListModel::createNote(const QString &title) {
  createDocument(noteFormatId(), title);
}

void NoteListModel::createFleetingNote() { createDocument(noteFormatId(), {}); }

void NoteListModel::makeFolder(const QString &name) {
  if (workspace() != nullptr) {
    workspace()->makeFolder(name);
  }
}

void NoteListModel::rename(const QString &path, const QString &newName) {
  if (workspace() != nullptr) {
    workspace()->rename({.path = path, .newName = newName});
  }
}

void NoteListModel::moveToBin(const QStringList &paths) {
  if (workspace() != nullptr && !paths.isEmpty()) {
    workspace()->moveToBin(paths);
  }
}

void NoteListModel::setPinned(const QStringList &paths, bool pinned) {
  const QStringList notes = notePathsIn(paths);
  if (workspace() != nullptr && !notes.isEmpty()) {
    workspace()->setMark(notes, Mark::Pinned, pinned);
  }
}

void NoteListModel::setBookmarked(const QStringList &paths, bool bookmarked) {
  const QStringList notes = notePathsIn(paths);
  if (workspace() != nullptr && !notes.isEmpty()) {
    workspace()->setMark(notes, Mark::Bookmarked, bookmarked);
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
  case FormatIconRole:
    return m_formats ? m_formats->iconOf(row.format) : QUrl();
  case IsNoteRole:
    return row.isNote;
  default:
    return {};
  }
}

QHash<int, QByteArray> NoteListModel::roleNames() const {
  return {{KindRole, "kind"},         {PathRole, "path"},
          {NameRole, "name"},         {TitleRole, "title"},
          {PreviewRole, "preview"},   {DateRole, "date"},
          {PinnedRole, "pinned"},     {BookmarkedRole, "bookmarked"},
          {SelectedRole, "selected"}, {FormatIconRole, "formatIcon"},
          {IsNoteRole, "isNote"}};
}

void NoteListModel::load() {
  const int load = startLoad();
  if (workspace() == nullptr || !m_configuration ||
      workspace()->repositoryId().isEmpty()) {
    show({}, false);
    return;
  }
  workspace()
      ->listFolder(workspace()->folder(), m_configuration->noteOrder())
      .then(this,
            [this, load](const std::expected<FolderContent, QString> &content) {
              if (!isLatest(load)) {
                return;
              }
              if (!content) {
                show({}, false);
                Q_EMIT failed(content.error());
                return;
              }
              show(*content, keepsRows(load));
            });
}

void NoteListModel::show(const FolderContent &content, bool keepsRows) {
  const qsizetype size =
      content.folders.size() + content.notes.size() + content.files.size();
  QList<Row> rows;
  rows.reserve(size);
  QStringList names;
  names.reserve(size);
  for (const FolderEntry &folder : content.folders) {
    rows.append({.kind = Kind::Folder,
                 .path = folder.path,
                 .name = folder.name,
                 .title = folder.name,
                 .preview = {},
                 .modified = {},
                 .pinned = false,
                 .bookmarked = false,
                 .format = {},
                 .isNote = false});
  }
  for (const IndexedDocument &document : content.notes) {
    const DocumentFormat *format =
        workspace() != nullptr ? workspace()->formats().format(document.format)
                               : nullptr;
    rows.append({.kind = Kind::Document,
                 .path = document.path,
                 .name = document.fileName,
                 .title = document.title,
                 .preview = document.preview,
                 .modified = document.modified,
                 .pinned = document.pinned,
                 .bookmarked = document.bookmarked,
                 .format = document.format,
                 .isNote = format != nullptr && format->isNote()});
  }
  for (const Row &row : std::as_const(rows)) {
    names.append(row.name);
  }
  const bool showsFiles = m_configuration && m_configuration->showsOtherFiles();
  for (const FolderEntry &file : content.files) {
    names.append(file.name);
    if (showsFiles) {
      rows.append({.kind = Kind::File,
                   .path = file.path,
                   .name = file.name,
                   .title = file.name,
                   .preview = {},
                   .modified = file.modified,
                   .pinned = false,
                   .bookmarked = false,
                   .format = {},
                   .isNote = false});
    }
  }
  m_names = std::move(names);
  if (keepsRows) {
    updateRows(m_rows, rows, [](const Row &row) { return row.path; });
  } else {
    beginResetModel();
    m_rows = std::move(rows);
    endResetModel();
  }
  const bool selecting = !m_selected.isEmpty();
  QSet<QString> paths;
  for (const Row &row : std::as_const(m_rows)) {
    paths.insert(row.path);
  }
  m_selected.intersect(paths);
  if (selecting) {
    Q_EMIT selectionChanged();
  }
}

QList<const NoteListModel::Row *> NoteListModel::selectedNotes() const {
  QList<const Row *> notes;
  for (const Row &row : m_rows) {
    if (row.isNote && m_selected.contains(row.path)) {
      notes.append(&row);
    }
  }
  return notes;
}

QStringList NoteListModel::notePathsIn(const QStringList &paths) const {
  QStringList notes;
  for (const Row &row : m_rows) {
    if (row.isNote && paths.contains(row.path)) {
      notes.append(row.path);
    }
  }
  return notes;
}
