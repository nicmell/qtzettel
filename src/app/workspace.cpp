#include "workspace.h"

#include "apppaths.h"
#include "fileoperations.h"
#include "filestore.h"
#include "htmlentities.h"
#include "localstate.h"
#include "notemetadata.h"
#include "recyclebin.h"
#include "repositoryconfig.h"
#include "repositoryregistry.h"
#include "tasks.h"
#include "textfile.h"

#include <StorageKit/Dir.h>
#include <StorageKit/File.h>
#include <StorageKit/FileInfo.h>

#include <QCollator>
#include <QDir>
#include <QUrl>
#include <QtConcurrentRun>

#include <algorithm>
#include <optional>
#include <tuple>
#include <utility>
#include <variant>

using namespace Qt::StringLiterals;

namespace {

// The repository that the workspace has open.
struct OpenRepository {
  Repository repository;
  QUrl root;
  FileStore store;
  DocumentIndex index;
  LocalState state;
  RecycleBin bin;
};

// The text and the stamp of a read or a save of a note.
struct NoteRead {
  QString path;
  QString text;
  NoteFile file;
  // The reads that task taps of the worker turned into this one. A tap from
  // a pane that still shows one of them goes on this read.
  QList<FileStamp> earlier;
};

// The last save of the editor: the stamp of the read that its text starts
// from, and the stamp of what it wrote.
struct EditorSave {
  QUuid repository;
  QString path;
  FileStamp from;
  FileStamp written;
};

} // namespace

struct WorkerState {
  AppPaths paths;
  const FormatRegistry *formats;
  Clock clock;
  std::optional<RepositoryRegistry> registry;
  std::optional<OpenRepository> open;
  // A task tap saves over it.
  std::optional<NoteRead> note;
  // The editor sends each save with the read that its text starts from, also
  // before it hears of the save before it.
  std::optional<EditorSave> editorSave;
};

namespace {

template <typename Work>
auto onWorker(QThreadPool &pool, WorkerState &state, Work work) {
  return QtConcurrent::run(
      &pool, [&state, task = std::move(work)] { return task(state); });
}

QUrl rootOf(const AppPaths &paths, QUuid repository) {
  return QUrl::fromLocalFile(paths.baseUrl().toLocalFile() + u'/' +
                             AppPaths::repository(repository));
}

QString idText(QUuid id) { return id.toString(QUuid::WithoutBraces); }

QString noRepository() { return Workspace::tr("No repository is open"); }

std::expected<OpenRepository, QString>
openRepository(const WorkerState &state, const Repository &repository) {
  auto index =
      DocumentIndex::open(state.paths, repository, *state.formats, state.clock);
  if (!index) {
    return std::unexpected(index.error());
  }
  // A note that the scan cannot read keeps its rows, and the next scan tries
  // it again.
  if (const auto scanned = index->scan(); !scanned) {
    return std::unexpected(scanned.error());
  }
  auto local = LocalState::open(state.paths, repository.id, state.clock);
  if (!local) {
    return std::unexpected(local.error());
  }
  RecycleBin bin(state.paths, repository.id,
                 repository.properties.binExpiryDays, state.clock);
  if (const auto expired = bin.deleteExpired(); !expired) {
    return std::unexpected(expired.error());
  }
  const QUrl root = rootOf(state.paths, repository.id);
  return OpenRepository{
      .repository = repository,
      .root = root,
      .store = FileStore(root, *state.formats, state.clock),
      .index = std::move(*index),
      .state = std::move(*local),
      .bin = std::move(bin),
  };
}

std::expected<Repository, QString> repositoryWithId(const WorkerState &state,
                                                    QUuid id) {
  if (!state.registry) {
    return std::unexpected(noRepository());
  }
  const QList<Repository> &repositories = state.registry->repositories();
  const auto found = std::ranges::find(repositories, id, &Repository::id);
  if (found == repositories.cend()) {
    return std::unexpected(
        Workspace::tr("No repository has the ID %1").arg(idText(id)));
  }
  return *found;
}

WorkerView viewOf(const WorkerState &state, const QString &error) {
  return {.open = state.open ? state.open->repository : Repository(),
          .repositories = state.registry ? state.registry->repositories()
                                         : QList<Repository>(),
          .start =
              state.registry ? state.registry->startRepository() : std::nullopt,
          .reopened = false,
          .note = {},
          .error = error};
}

// Closes the open repository first, so that its connections never outlive it.
// After an error, no repository is open.
WorkerView switchOn(WorkerState &state, const Repository &repository) {
  state.open.reset();
  auto open = openRepository(state, repository);
  if (!open) {
    return viewOf(state, open.error());
  }
  state.open.emplace(std::move(*open));
  return viewOf(state, {});
}

// The repository and the note that the app opens at start.
struct StartChoice {
  Repository repository;
  QString note;
};

// REPO-06: the visible repository with the note opened last, and that note.
// A repository whose state cannot be read has no last note.
std::optional<StartChoice> lastOpenedNote(const WorkerState &state,
                                          const RepositoryRegistry &registry) {
  std::optional<StartChoice> choice;
  QDateTime latest;
  for (const Repository &repository : registry.repositories()) {
    if (repository.hidden) {
      continue;
    }
    // Each state closes on this thread at the end of its turn.
    const auto local =
        LocalState::open(state.paths, repository.id, state.clock);
    const auto last = local ? local->lastOpen() : std::nullopt;
    if (last && *last && (!choice || (*last)->time > latest)) {
      choice = StartChoice{.repository = repository, .note = (*last)->path};
      latest = (*last)->time;
    }
  }
  return choice;
}

// REPO-06: the start repository, or else the note opened last, or else the
// first visible repository.
StartChoice startChoiceOf(const WorkerState &state,
                          const RepositoryRegistry &registry) {
  const QList<Repository> &repositories = registry.repositories();
  if (const auto start = registry.startRepository()) {
    const auto found = std::ranges::find(repositories, *start, &Repository::id);
    if (found != repositories.cend()) {
      return StartChoice{.repository = *found, .note = {}};
    }
  }
  if (auto last = lastOpenedNote(state, registry)) {
    return *std::move(last);
  }
  const auto visible =
      std::ranges::find(repositories, false, &Repository::hidden);
  return StartChoice{.repository = visible != repositories.cend()
                                       ? *visible
                                       : repositories.constFirst(),
                     .note = {}};
}

WorkerView startOn(WorkerState &state) {
  if (!QDir().mkpath(state.paths.baseUrl().toLocalFile())) {
    return viewOf(state, Workspace::tr("Could not make the data folder %1")
                             .arg(state.paths.baseUrl().toLocalFile()));
  }
  auto loaded = RepositoryRegistry::load(state.paths, *state.formats);
  if (!loaded) {
    return viewOf(state, loaded.error());
  }
  RepositoryRegistry &registry = state.registry.emplace(std::move(*loaded));
  std::optional<NoteLocation> introduction;
  // GEN-10
  if (registry.repositories().isEmpty()) {
    auto first = registry.makeFirstRepository();
    if (!first) {
      return viewOf(state, first.error());
    }
    introduction = *std::move(first);
  }
  const StartChoice choice =
      introduction
          ? StartChoice{.repository = registry.repositories().constFirst(),
                        .note = introduction->path}
          : startChoiceOf(state, registry);
  WorkerView view = switchOn(state, choice.repository);
  if (state.open && !choice.note.isEmpty()) {
    const auto indexed = state.open->index.documentAt(choice.note);
    view.note = indexed && *indexed ? choice.note : QString();
  }
  return view;
}

template <typename Change>
WorkerView changeRegistryOn(WorkerState &state, Change change) {
  if (!state.registry) {
    return viewOf(state, noRepository());
  }
  const auto changed = change(*state.registry);
  return viewOf(state, changed.error_or({}));
}

// The order of the repositories after a move of `id` by `offset` places.
QList<QUuid> orderAfterMove(const QList<Repository> &repositories, QUuid id,
                            int offset) {
  QList<QUuid> order;
  order.reserve(repositories.size());
  for (const Repository &repository : repositories) {
    order.append(repository.id);
  }
  const qsizetype from = order.indexOf(id);
  const qsizetype target = from + offset;
  if (from >= 0 && target >= 0 && target < order.size()) {
    order.move(from, target);
  }
  return order;
}

std::expected<void, QString>
saveConfigurationOn(const WorkerState &state, QUuid id,
                    const RepositorySettings &settings) {
  const QUrl root = rootOf(state.paths, id);
  auto config = RepositoryConfig::load(root);
  if (!config) {
    return std::unexpected(config.error());
  }
  config->setUidRegex(settings.uidRegex);
  config->setExcludedPaths(settings.excludedPaths);
  config->setExcludedTags(settings.excludedTags);
  return config->save(root);
}

WorkerView saveRepositoryOn(WorkerState &state,
                            const RepositorySettings &settings) {
  if (!state.registry) {
    return viewOf(state, noRepository());
  }
  RepositoryRegistry &registry = *state.registry;
  QUuid id = settings.id;
  if (id.isNull()) {
    const auto created = registry.create(settings.title);
    if (!created) {
      return viewOf(state, created.error());
    }
    id = created->id;
  } else if (const auto renamed = registry.rename(id, settings.title);
             !renamed) {
    return viewOf(state, renamed.error());
  }
  if (const auto set = registry.setProperties(id, settings.properties); !set) {
    return viewOf(state, set.error());
  }
  if (const auto saved = saveConfigurationOn(state, id, settings); !saved) {
    return viewOf(state, saved.error());
  }
  if (!state.open || state.open->repository.id != id) {
    return viewOf(state, {});
  }
  const auto repository = repositoryWithId(state, id);
  if (!repository) {
    return viewOf(state, repository.error());
  }
  WorkerView view = switchOn(state, *repository);
  view.reopened = view.error.isEmpty();
  return view;
}

std::expected<RepositorySettings, QString> settingsOn(const WorkerState &state,
                                                      QUuid id) {
  const auto repository = repositoryWithId(state, id);
  if (!repository) {
    return std::unexpected(repository.error());
  }
  const auto config = RepositoryConfig::load(rootOf(state.paths, id));
  if (!config) {
    return std::unexpected(config.error());
  }
  return RepositorySettings{.id = id,
                            .title = repository->title,
                            .properties = repository->properties,
                            .uidRegex = config->uidRegex(),
                            .excludedPaths = config->excludedPaths(),
                            .excludedTags = config->excludedTags()};
}

std::expected<AttributeContent, QString> attributesOn(const WorkerState &state,
                                                      const QStringList &keys) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  const DocumentIndex &index = state.open->index;
  auto tags = index.tags();
  if (!tags) {
    return std::unexpected(tags.error());
  }
  auto authors = index.authors();
  if (!authors) {
    return std::unexpected(authors.error());
  }
  AttributeContent content{.tags = std::move(*tags),
                           .authors = std::move(*authors),
                           .properties = {}};
  for (const QString &key : keys) {
    auto values = index.attributeValues(key);
    if (!values) {
      return std::unexpected(values.error());
    }
    content.properties.append({.key = key, .values = std::move(*values)});
  }
  return content;
}

std::expected<QList<IndexedDocument>, QString>
recentOn(const WorkerState &state, int count) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  const auto paths = state.open->state.recentNotes(count);
  if (!paths) {
    return std::unexpected(paths.error());
  }
  QList<IndexedDocument> notes;
  notes.reserve(paths->size());
  for (const QString &path : *paths) {
    const auto note = state.open->index.documentAt(path);
    if (!note) {
      return std::unexpected(note.error());
    }
    // A note that went away keeps its opens.
    if (*note) {
      notes.append(**note);
    }
  }
  return notes;
}

void sortByName(QList<FolderEntry> &entries) {
  const QCollator collator;
  std::ranges::sort(
      entries, [&collator](const FolderEntry &left, const FolderEntry &right) {
        return collator.compare(left.name, right.name) < 0;
      });
}

std::expected<FolderContent, QString>
listOn(const WorkerState &state, const QString &folder, DocumentOrder order) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  const OpenRepository &open = *state.open;
  const auto config = RepositoryConfig::load(open.root);
  if (!config) {
    return std::unexpected(config.error());
  }
  const auto entries = open.store.list(folder);
  if (!entries) {
    return std::unexpected(entries.error());
  }
  const auto openCounts = open.state.openCounts();
  if (!openCounts) {
    return std::unexpected(openCounts.error());
  }
  auto notes = open.index.documentsIn(folder, order, *openCounts);
  if (!notes) {
    return std::unexpected(notes.error());
  }
  FolderContent content{.folders = {}, .notes = std::move(*notes), .files = {}};
  for (const StorageKit::FileInfo &entry : *entries) {
    FolderEntry item{.path = pathIn(folder, entry.fileName()),
                     .name = entry.fileName(),
                     .modified = entry.lastModified()};
    // REPO-17
    if (config->isExcluded(item.path)) {
      continue;
    }
    if (entry.isDir()) {
      content.folders.append(std::move(item));
    } else if (open.store.formats().formatOf(item.name) == nullptr) {
      content.files.append(std::move(item));
    }
  }
  sortByName(content.folders);
  sortByName(content.files);
  return content;
}

// An image source, and the note that holds it.
struct NoteImage {
  QString source;
  QString notePath;
};

// VIEW-14: the path of the file of `image` in the repository, from the root
// for a leading /, else from the folder of the note. None for a path above the
// root.
std::optional<QString> imagePathOf(const NoteImage &image) {
  const QString decoded =
      decodeEntities(QUrl::fromPercentEncoding(image.source.toUtf8()));
  QString cleaned = QDir::cleanPath(
      decoded.startsWith(u'/') ? decoded.sliced(1)
                               : pathIn(parentOf(image.notePath), decoded));
  if (cleaned.isEmpty() || cleaned == u"." || cleaned == u".." ||
      cleaned.startsWith(u"../") || cleaned.startsWith(u'/')) {
    return std::nullopt;
  }
  return cleaned;
}

QStringList fileNamesIn(const FileStore &store, const QString &folder) {
  QStringList names;
  if (const auto entries = store.list(folder)) {
    for (const StorageKit::FileInfo &entry : *entries) {
      if (!entry.isDir()) {
        names.append(entry.fileName());
      }
    }
  }
  return names;
}

// `name` of `names`, else the name that differs from it only in letter case,
// else an empty name.
QString nameLike(const QStringList &names, const QString &name) {
  if (names.contains(name)) {
    return name;
  }
  const auto found = std::ranges::find_if(names, [&name](const QString &entry) {
    return entry.compare(name, Qt::CaseInsensitive) == 0;
  });
  return found == names.cend() ? QString() : *found;
}

QHash<QString, QString> imageFilesOf(const FileStore &store,
                                     const QString &notePath,
                                     const QStringList &sources) {
  QHash<QString, QString> files;
  QHash<QString, QStringList> listings;
  for (const QString &source : sources) {
    if (hasUriScheme(source)) {
      continue;
    }
    const std::optional<QString> path =
        imagePathOf({.source = source, .notePath = notePath});
    if (!path) {
      files.insert(source, {});
      continue;
    }
    const QString folder = parentOf(*path);
    if (!listings.contains(folder)) {
      listings.insert(folder, fileNamesIn(store, folder));
    }
    const QString name = nameLike(listings.value(folder), nameOf(*path));
    files.insert(source, name.isEmpty() ? QString() : pathIn(folder, name));
  }
  return files;
}

// The text of the note at `path`, and the read that a save of it checks.
std::expected<NoteRead, QString> readText(const FileStore &store,
                                          const QString &path) {
  auto content = store.read(path);
  if (!content) {
    return std::unexpected(content.error());
  }
  DecodedText decoded = decodeText(content->bytes);
  return NoteRead{.path = path,
                  .text = std::move(decoded.text),
                  .file = NoteFile{decoded.file, content->stamp},
                  .earlier = {}};
}

// Refuses a note that a save cannot keep, with its path.
std::expected<std::variant<FileStamp, ConflictCopy>, QString>
saveText(FileStore &store, const QString &path, QStringView text,
         const NoteFile &file) {
  const auto bytes = encodeText(text, static_cast<const TextFile &>(file));
  if (!bytes) {
    return std::unexpected(Workspace::tr("%1: %2").arg(path, bytes.error()));
  }
  return store.save(path, *bytes, file.stamp);
}

// A read of the note that is open or that opens.
std::expected<NoteContent, QString> readOn(WorkerState &state,
                                           const QString &path) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  const OpenRepository &open = *state.open;
  auto note = readText(open.store, path);
  if (!note) {
    return std::unexpected(note.error());
  }
  const auto config = RepositoryConfig::load(open.root);
  if (!config) {
    return std::unexpected(config.error());
  }
  auto links = open.index.linkResolver();
  if (!links) {
    return std::unexpected(links.error());
  }
  const auto openCounts = open.state.openCounts();
  if (!openCounts) {
    return std::unexpected(openCounts.error());
  }
  NoteContent content{
      .path = path,
      .text = std::move(note->text),
      .file = note->file,
      .metadata = {},
      .openCount = openCounts->value(path),
      .links = std::move(*links),
      .images = {},
      // Best effort: a note opens also without its editor state.
      .editor = open.state.editorState(path).value_or(EditorState{}),
  };
  content.metadata =
      readMetadata({.fileName = nameOf(path),
                    .modified = content.file.stamp.modified,
                    .text = content.text},
                   *config, open.repository.properties.titleSource);
  content.images = imageFilesOf(open.store, path, content.metadata.images);
  state.note = NoteRead{
      .path = path, .text = content.text, .file = content.file, .earlier = {}};
  return content;
}

// The tap goes on the read that the pane shows. When the worker read the note
// again since then, the line can be another one, and the tap does nothing.
std::expected<NoteContent, QString> toggleOn(WorkerState &state,
                                             const NoteRead &shown, int line) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  const QString &path = shown.path;
  NoteRead base = shown;
  if (state.note && state.note->path == path) {
    if (state.note->file.stamp != shown.file.stamp &&
        !state.note->earlier.contains(shown.file.stamp)) {
      return std::unexpected(
          Workspace::tr("%1 changed, so the tap did nothing").arg(path));
    }
    base = *state.note;
  }
  OpenRepository &open = *state.open;
  const std::optional<QString> text = withTaskToggled(base.text, line);
  if (!text) {
    return std::unexpected(Workspace::tr("Line %1 of %2 holds no task")
                               .arg(QString::number(line + 1), path));
  }
  const auto saved = saveText(open.store, path, *text, base.file);
  if (!saved) {
    return std::unexpected(saved.error());
  }
  if (const auto *copy = std::get_if<ConflictCopy>(&*saved)) {
    // Best effort: the next scan finds the copy too.
    std::ignore = open.index.updateDocument(copy->path);
    return std::unexpected(
        Workspace::tr("%1 changed outside the app, so the tap went to %2")
            .arg(path, copy->path));
  }
  if (const auto updated = open.index.updateDocument(path); !updated) {
    return std::unexpected(updated.error());
  }
  QList<FileStamp> earlier = std::move(base.earlier);
  earlier.append(base.file.stamp);
  auto read = readOn(state, path);
  if (read && state.note) {
    state.note->earlier = std::move(earlier);
  }
  return read;
}

// What the worker did for a save of the editor.
struct EditorSaveDone {
  std::expected<std::variant<FileStamp, ConflictCopy>, QString> saved;
  // The open note, read again after the save.
  std::optional<NoteContent> note;
  // An error after the save, which kept the text.
  QString error;
};

// The read that a save of the editor checks: the one that its text starts
// from, or what the save before it wrote.
NoteFile baseOf(const WorkerState &state, const NoteEdit &edit) {
  NoteFile file = edit.file;
  if (state.editorSave && state.editorSave->repository == edit.repository &&
      state.editorSave->path == edit.path &&
      state.editorSave->from == edit.file.stamp) {
    file.stamp = state.editorSave->written;
  }
  return file;
}

std::expected<std::variant<FileStamp, ConflictCopy>, QString>
saveIn(WorkerState &state, FileStore &store, const NoteEdit &edit) {
  auto saved = saveText(store, edit.path, edit.text, baseOf(state, edit));
  if (saved) {
    if (const auto *stamp = std::get_if<FileStamp>(&*saved)) {
      state.editorSave = EditorSave{.repository = edit.repository,
                                    .path = edit.path,
                                    .from = edit.file.stamp,
                                    .written = *stamp};
    }
  }
  return saved;
}

EditorSaveDone saveOn(WorkerState &state, const NoteEdit &edit) {
  if (!state.open) {
    return {.saved = std::unexpected(noRepository()),
            .note = std::nullopt,
            .error = {}};
  }
  OpenRepository &open = *state.open;
  // The repository closed after the edit: its index reads the note at its
  // next open.
  if (edit.repository != open.repository.id) {
    const auto repository = repositoryWithId(state, edit.repository);
    if (!repository) {
      return {.saved = std::unexpected(repository.error()),
              .note = std::nullopt,
              .error = {}};
    }
    FileStore store(rootOf(state.paths, repository->id), *state.formats,
                    state.clock);
    return {
        .saved = saveIn(state, store, edit), .note = std::nullopt, .error = {}};
  }
  EditorSaveDone done{.saved = saveIn(state, open.store, edit),
                      .note = std::nullopt,
                      .error = {}};
  if (!done.saved) {
    return done;
  }
  QStringList changed{edit.path};
  if (const auto *copy = std::get_if<ConflictCopy>(&*done.saved)) {
    changed.append(copy->path);
  }
  for (const QString &path : std::as_const(changed)) {
    if (const auto updated = open.index.updateDocument(path);
        !updated && done.error.isEmpty()) {
      done.error = updated.error();
    }
  }
  if (state.note && state.note->path == edit.path) {
    auto read = readOn(state, edit.path);
    if (read) {
      done.note = *std::move(read);
    } else if (done.error.isEmpty()) {
      done.error = read.error();
    }
  }
  return done;
}

// The names that `folder` of `store` holds.
std::expected<QStringList, QString> namesIn(const FileStore &store,
                                            const QString &folder) {
  const auto entries = store.list(folder);
  if (!entries) {
    return std::unexpected(entries.error());
  }
  QStringList names;
  names.reserve(entries->size());
  for (const StorageKit::FileInfo &entry : *entries) {
    names.append(entry.fileName());
  }
  return names;
}

std::expected<NotesChange, QString> createOn(WorkerState &state,
                                             const NewDocument &document) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  OpenRepository &open = *state.open;
  const DocumentFormat *format = state.formats->format(document.formatId);
  if (format == nullptr) {
    return std::unexpected(
        Workspace::tr("No format has the ID %1").arg(document.formatId));
  }
  const QDateTime now = state.clock();
  const RepositoryProperties &properties = open.repository.properties;
  const QString title =
      document.title.isEmpty() && properties.dateFormat.isEmpty()
          ? now.toString(u"yyyyMMddHHmmss")
          : document.title;
  const auto names = namesIn(open.store, document.folder);
  if (!names) {
    return std::unexpected(names.error());
  }
  const auto file = format->newFile(
      {.title = title, .properties = &properties, .now = now, .names = *names});
  if (!file) {
    return std::unexpected(file.error());
  }
  auto path = open.store.create(document.folder, file->fileName, file->bytes);
  if (!path) {
    return std::unexpected(path.error());
  }
  if (const auto updated = open.index.updateDocument(*path); !updated) {
    return std::unexpected(updated.error());
  }
  return NotesChange{
      .created = *path, .moved = {}, .removed = {}, .changed = {}};
}

std::expected<NotesChange, QString> renameOn(WorkerState &state,
                                             const Renaming &renaming) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  OpenRepository &open = *state.open;
  const bool folder =
      StorageKit::File(StorageKit::Dir(open.root), renaming.path)
          .fileInfo()
          .isDir();
  const auto renamed = open.store.rename(renaming);
  if (!renamed) {
    return std::unexpected(renamed.error());
  }
  const PathChange change{.from = renaming.path, .to = *renamed};
  const QString stateError = open.state.move(change).error_or({});
  if (folder) {
    if (const auto scanned = open.index.scan(); !scanned) {
      return std::unexpected(scanned.error());
    }
  } else {
    for (const QString &path : {change.from, change.to}) {
      if (const auto updated = open.index.updateDocument(path); !updated) {
        return std::unexpected(updated.error());
      }
    }
  }
  if (!stateError.isEmpty()) {
    return std::unexpected(stateError);
  }
  return NotesChange{
      .created = {}, .moved = {change}, .removed = {}, .changed = {}};
}

std::expected<NotesChange, QString> binOn(WorkerState &state,
                                          const QStringList &paths) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  OpenRepository &open = *state.open;
  const auto moved = open.bin.moveToBin(paths);
  // The index forgets what left, also after a move that stopped halfway.
  const auto scanned = open.index.scan();
  const auto expired = open.bin.deleteExpired();
  for (const QString &error :
       {moved.error_or({}), scanned.error_or({}), expired.error_or({})}) {
    if (!error.isEmpty()) {
      return std::unexpected(error);
    }
  }
  return NotesChange{
      .created = {}, .moved = {}, .removed = paths, .changed = {}};
}

std::expected<void, QString> markOn(OpenRepository &open, const QString &path,
                                    Mark mark, bool marked) {
  const DocumentFormat *format = open.store.formats().formatOf(nameOf(path));
  if (format == nullptr || !format->isNote()) {
    return std::unexpected(
        Workspace::tr("%1 is not a note, so it has no frontmatter").arg(path));
  }
  const auto content = open.store.read(path);
  if (!content) {
    return std::unexpected(content.error());
  }
  const auto bytes = format->withMark(content->bytes, mark, marked);
  if (!bytes) {
    return std::unexpected(Workspace::tr("%1: %2").arg(path, bytes.error()));
  }
  const auto saved = open.store.save(path, *bytes, content->stamp);
  if (!saved) {
    return std::unexpected(saved.error());
  }
  if (const auto *copy = std::get_if<ConflictCopy>(&*saved)) {
    return std::unexpected(
        Workspace::tr("%1 changed during the change, which went to %2")
            .arg(path, copy->path));
  }
  return open.index.updateDocument(path);
}

std::expected<NotesChange, QString> markAllOn(WorkerState &state,
                                              const QStringList &paths,
                                              Mark mark, bool marked) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  for (const QString &path : paths) {
    if (const auto changed = markOn(*state.open, path, mark, marked);
        !changed) {
      return std::unexpected(changed.error());
    }
  }
  // The open note shows its change, and a task tap saves over it.
  NotesChange done;
  if (state.note && paths.contains(state.note->path)) {
    done.changed = state.note->path;
    if (auto read = readText(state.open->store, state.note->path)) {
      state.note = *std::move(read);
    }
  }
  return done;
}

std::expected<QStringList, QString> transferInto(const WorkerState &state,
                                                 OpenRepository &open,
                                                 const Transfer &transfer) {
  FileStore &source = open.store;
  if (transfer.repository == open.repository.id) {
    return transfer.mode == Transfer::Mode::Copy
               ? source.copy(transfer.paths, source, transfer.folder)
               : source.move(transfer.paths, source, transfer.folder);
  }
  const auto target = repositoryWithId(state, transfer.repository);
  if (!target) {
    return std::unexpected(target.error());
  }
  FileStore store(rootOf(state.paths, target->id), *state.formats, state.clock);
  return transfer.mode == Transfer::Mode::Copy
             ? source.copy(transfer.paths, store, transfer.folder)
             : source.move(transfer.paths, store, transfer.folder);
}

// The target repository reads its new notes at its next open.
std::expected<NotesChange, QString> transferOn(WorkerState &state,
                                               const Transfer &transfer) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  OpenRepository &open = *state.open;
  const auto targets = transferInto(state, open, transfer);
  const bool inside = transfer.repository == open.repository.id;
  const bool moved = transfer.mode == Transfer::Mode::Move;
  NotesChange change;
  QString error = targets.error_or({});
  if (targets && moved && inside) {
    for (qsizetype index = 0; index < targets->size(); ++index) {
      change.moved.append(
          {.from = transfer.paths.at(index), .to = targets->at(index)});
      if (const auto local = open.state.move(change.moved.constLast());
          !local && error.isEmpty()) {
        error = local.error();
      }
    }
  } else if (targets && moved) {
    change.removed = transfer.paths;
  }
  // A move that stopped halfway changed files too.
  if (const auto scanned = open.index.scan(); !scanned && error.isEmpty()) {
    error = scanned.error();
  }
  if (!error.isEmpty()) {
    return std::unexpected(error);
  }
  return change;
}

std::expected<NotesChange, QString> restoreOn(WorkerState &state, QUuid item) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  const auto restored = state.open->bin.restore(item);
  if (!restored) {
    return std::unexpected(restored.error());
  }
  if (const auto scanned = state.open->index.scan(); !scanned) {
    return std::unexpected(scanned.error());
  }
  return NotesChange{};
}

WorkerView expiryOn(WorkerState &state, int days) {
  if (!state.open || !state.registry) {
    return viewOf(state, noRepository());
  }
  OpenRepository &open = *state.open;
  RepositoryProperties properties = open.repository.properties;
  properties.binExpiryDays = days;
  if (const auto set =
          state.registry->setProperties(open.repository.id, properties);
      !set) {
    return viewOf(state, set.error());
  }
  open.repository.properties = properties;
  open.bin = RecycleBin(state.paths, open.repository.id, days, state.clock);
  return viewOf(state, {});
}

std::expected<QStringList, QString> foldersOn(const WorkerState &state,
                                              QUuid id) {
  const auto repository = repositoryWithId(state, id);
  if (!repository) {
    return std::unexpected(repository.error());
  }
  const QUrl root = rootOf(state.paths, id);
  const auto config = RepositoryConfig::load(root);
  if (!config) {
    return std::unexpected(config.error());
  }
  const FileStore store(root, *state.formats, state.clock);
  QStringList folders{QString()};
  for (qsizetype next = 0; next < folders.size(); ++next) {
    const auto entries = store.list(folders.at(next));
    if (!entries) {
      return std::unexpected(entries.error());
    }
    for (const StorageKit::FileInfo &entry : *entries) {
      const QString path = pathIn(folders.at(next), entry.fileName());
      if (entry.isDir() && !config->isExcluded(path) &&
          !isSymbolicLink(root, path)) {
        folders.append(path);
      }
    }
  }
  const QCollator collator;
  std::ranges::sort(folders,
                    [&collator](const QString &left, const QString &right) {
                      return collator.compare(left, right) < 0;
                    });
  return folders;
}

// What the worker did around a task of Workspace::work().
struct WorkDone {
  // The error of the repository of the task, when it did not open.
  std::expected<void, QString> opened;
  QStringList written;
  // True when the task ran in the open repository.
  bool open = false;
  // The first error of the index after the task.
  QString indexError;
};

WorkDone workOn(WorkerState &state, QUuid id,
                const std::function<void(DocumentWork &)> &task) {
  if (state.open && state.open->repository.id == id) {
    OpenRepository &open = *state.open;
    const auto config = RepositoryConfig::load(open.root);
    if (!config) {
      return {.opened = std::unexpected(config.error()),
              .written = {},
              .open = false,
              .indexError = {}};
    }
    DocumentWork work{.files = &open.store,
                      .config = &*config,
                      .repository = &open.repository,
                      .index = &open.index,
                      .state = &open.state,
                      .written = {}};
    task(work);
    WorkDone done{
        .opened = {}, .written = work.written, .open = true, .indexError = {}};
    for (const QString &path : std::as_const(done.written)) {
      if (const auto updated = open.index.updateDocument(path);
          !updated && done.indexError.isEmpty()) {
        done.indexError = updated.error();
      }
    }
    return done;
  }
  // The index of a repository that is not open reads the files at its next
  // open.
  const auto repository = repositoryWithId(state, id);
  if (!repository) {
    return {.opened = std::unexpected(repository.error()),
            .written = {},
            .open = false,
            .indexError = {}};
  }
  const QUrl root = rootOf(state.paths, id);
  const auto config = RepositoryConfig::load(root);
  if (!config) {
    return {.opened = std::unexpected(config.error()),
            .written = {},
            .open = false,
            .indexError = {}};
  }
  FileStore store(root, *state.formats, state.clock);
  DocumentWork work{.files = &store,
                    .config = &*config,
                    .repository = &*repository,
                    .index = nullptr,
                    .state = nullptr,
                    .written = {}};
  task(work);
  return {
      .opened = {}, .written = work.written, .open = false, .indexError = {}};
}

// `path` after `change`, or `path` itself when the change does not touch it.
QString pathAfter(const QString &path, const PathChange &change) {
  if (path == change.from) {
    return change.to;
  }
  if (path.startsWith(change.from + u'/')) {
    return change.to + path.sliced(change.from.size());
  }
  return path;
}

} // namespace

namespace {

// SYNC-11: reads the notes that a sync changed again.
std::expected<NotesChange, QString> indexAfterSync(WorkerState &state,
                                                   QUuid repository,
                                                   const QStringList &changed) {
  if (!state.open || state.open->repository.id != repository) {
    return NotesChange{};
  }
  DocumentIndex &index = state.open->index;
  // A new configuration changes what the index holds of each note.
  if (changed.contains(RepositoryConfig::filePath())) {
    if (const auto scanned = index.scan(); !scanned) {
      return std::unexpected(scanned.error());
    }
    return NotesChange{};
  }
  for (const QString &path : changed) {
    if (const auto updated = index.updateDocument(path); !updated) {
      return std::unexpected(updated.error());
    }
  }
  return NotesChange{};
}

} // namespace

Workspace::Workspace(const QString &dataFolder, const FormatRegistry &formats,
                     Clock clock, QObject *parent)
    : QObject(parent), m_paths(dataFolder), m_formats(&formats), m_clock(clock),
      m_state(std::make_unique<WorkerState>(
          WorkerState{.paths = m_paths,
                      .formats = &formats,
                      .clock = std::move(clock),
                      .registry = std::nullopt,
                      .open = std::nullopt,
                      .note = std::nullopt,
                      .editorSave = std::nullopt})) {
  m_pool.setMaxThreadCount(1);
  m_pool.setExpiryTimeout(-1);
  start();
}

Workspace::~Workspace() {
  // The connections of SQLite close on the thread that opened them.
  m_pool.start([state = m_state.get()] {
    state->open.reset();
    state->registry.reset();
  });
  m_pool.waitForDone();
}

const FormatRegistry &Workspace::formats() const { return *m_formats; }

QString Workspace::repositoryId() const {
  return m_repository.id.isNull() ? QString() : idText(m_repository.id);
}

void Workspace::setRepositoryId(const QString &id) {
  const QUuid repository = QUuid::fromString(id);
  if (repository == m_repository.id) {
    return;
  }
  Q_EMIT aboutToChangeDocument();
  onWorker(m_pool, *m_state, [repository](WorkerState &state) {
    const auto found = repositoryWithId(state, repository);
    return found ? switchOn(state, *found) : viewOf(state, found.error());
  }).then(this, [this](const WorkerView &view) { show(view); });
}

QString Workspace::repositoryTitle() const { return m_repository.title; }

int Workspace::binExpiryDays() const {
  return m_repository.properties.binExpiryDays;
}

void Workspace::setBinExpiryDays(int days) {
  if (days == binExpiryDays()) {
    return;
  }
  onWorker(m_pool, *m_state, [days](WorkerState &state) {
    return expiryOn(state, days);
  }).then(this, [this](const WorkerView &view) {
    if (!view.error.isEmpty()) {
      Q_EMIT failed(view.error);
      return;
    }
    m_repositories = view.repositories;
    m_repository = view.open;
    Q_EMIT binExpiryDaysChanged();
    Q_EMIT binChanged();
  });
}

int Workspace::maxBinExpiryDays() { return ::maxBinExpiryDays; }

const QList<Repository> &Workspace::repositories() const {
  return m_repositories;
}

QString Workspace::startRepositoryId() const {
  return m_startRepository ? idText(*m_startRepository) : QString();
}

void Workspace::setStartRepositoryId(const QString &id) {
  const std::optional<QUuid> start =
      id.isEmpty() ? std::nullopt : std::optional(QUuid::fromString(id));
  if (start == m_startRepository) {
    return;
  }
  onWorker(m_pool, *m_state, [start](WorkerState &state) {
    return changeRegistryOn(state, [&start](RepositoryRegistry &registry) {
      return registry.setStartRepository(start);
    });
  }).then(this, [this](const WorkerView &view) { show(view); });
}

void Workspace::createRepositoryAtOnce() {
  onWorker(m_pool, *m_state, [](WorkerState &state) {
    return changeRegistryOn(state, [](RepositoryRegistry &registry) {
      return registry.createAtOnce();
    });
  }).then(this, [this](const WorkerView &view) { show(view); });
}

void Workspace::setRepositoryHidden(QUuid id, bool hidden) {
  onWorker(m_pool, *m_state, [id, hidden](WorkerState &state) {
    return changeRegistryOn(state, [id, hidden](RepositoryRegistry &registry) {
      return registry.setHidden(id, hidden);
    });
  }).then(this, [this](const WorkerView &view) { show(view); });
}

void Workspace::moveRepository(QUuid id, int offset) {
  onWorker(m_pool, *m_state, [id, offset](WorkerState &state) {
    return changeRegistryOn(state, [id, offset](RepositoryRegistry &registry) {
      return registry.reorder(
          orderAfterMove(registry.repositories(), id, offset));
    });
  }).then(this, [this](const WorkerView &view) { show(view); });
}

QFuture<std::expected<void, QString>>
Workspace::saveRepository(const RepositorySettings &settings) {
  return onWorker(m_pool, *m_state,
                  [settings](WorkerState &state) {
                    return saveRepositoryOn(state, settings);
                  })
      .then(this, [this](WorkerView view) -> std::expected<void, QString> {
        const QString error = std::exchange(view.error, {});
        show(view);
        if (!error.isEmpty()) {
          return std::unexpected(error);
        }
        return {};
      });
}

QFuture<std::expected<void, QString>>
Workspace::queueWork(QUuid repository,
                     std::function<void(DocumentWork &)> task) {
  return onWorker(m_pool, *m_state,
                  [repository, run = std::move(task)](WorkerState &state) {
                    return workOn(state, repository, run);
                  })
      .then(this,
            [this,
             repository](const WorkDone &done) -> std::expected<void, QString> {
              if (!done.opened) {
                return done.opened;
              }
              if (!done.indexError.isEmpty()) {
                Q_EMIT failed(done.indexError);
              }
              if (!done.written.isEmpty()) {
                Q_EMIT documentSaved(repository);
                if (done.open) {
                  Q_EMIT documentsChanged();
                }
              }
              return {};
            });
}

QFuture<void>
Workspace::queueAppWork(std::function<void(const AppPaths &)> task) {
  return onWorker(
      m_pool, *m_state,
      [run = std::move(task)](const WorkerState &state) { run(state.paths); });
}

void Workspace::leaveDocument() { Q_EMIT aboutToChangeDocument(); }

void Workspace::runOnWorker(std::function<void()> task) {
  onWorker(m_pool, *m_state,
           [job = std::move(task)](const WorkerState &) { job(); });
}

QFuture<std::expected<void, QString>>
Workspace::addRepository(const QString &title, QUuid id) {
  return onWorker(m_pool, *m_state,
                  [title, id](WorkerState &state) {
                    const WorkerView view = changeRegistryOn(
                        state, [&title, id](RepositoryRegistry &registry) {
                          return registry.create(title, id).transform(
                              [](const Repository &) {});
                        });
                    if (!view.error.isEmpty()) {
                      StorageKit::Dir data(state.paths.baseUrl());
                      // Best effort: no list names the folder.
                      std::ignore =
                          ::removeTree(data, AppPaths::repository(id));
                    }
                    return view;
                  })
      .then(this,
            [this](const WorkerView &view) { return showAndReport(view); });
}

QFuture<std::expected<void, QString>>
Workspace::saveSync(QUuid id, const SyncSettings &sync) {
  return onWorker(m_pool, *m_state,
                  [id, sync](WorkerState &state) {
                    WorkerView view = changeRegistryOn(
                        state, [id, &sync](RepositoryRegistry &registry) {
                          return registry.setSync(id, sync);
                        });
                    if (view.error.isEmpty() && state.open &&
                        state.open->repository.id == id) {
                      state.open->repository.sync = sync;
                      view.open = state.open->repository;
                    }
                    return view;
                  })
      .then(this,
            [this](const WorkerView &view) { return showAndReport(view); });
}

std::expected<void, QString> Workspace::showAndReport(const WorkerView &shown) {
  WorkerView view = shown;
  const QString error = std::exchange(view.error, {});
  show(view);
  if (!error.isEmpty()) {
    return std::unexpected(error);
  }
  return {};
}

QFuture<void> Workspace::beforeSync(QUuid) {
  Q_EMIT aboutToChangeDocument();
  return onWorker(m_pool, *m_state, [](const WorkerState &) {});
}

void Workspace::afterSync(QUuid repository, const QStringList &changed) {
  if (repository != m_repository.id) {
    return;
  }
  onWorker(m_pool, *m_state,
           [repository, changed](WorkerState &state) {
             return indexAfterSync(state, repository, changed);
           })
      .then(this,
            [this, changed](const std::expected<NotesChange, QString> &change) {
              finish(change);
              if (changed.contains(m_note.path)) {
                reloadNote(m_note.path);
              }
            });
}

void Workspace::requestSearch(const AttributeValue &value) {
  Q_EMIT searchRequested(value.attribute, value.value);
}

QString Workspace::folder() const { return m_folder; }

void Workspace::setFolder(const QString &folder) {
  if (folder == m_folder) {
    return;
  }
  m_folder = folder;
  Q_EMIT folderChanged();
}

QString Workspace::documentPath() const { return m_note.path; }

void Workspace::setDocumentPath(const QString &path) {
  Q_EMIT aboutToChangeDocument();
  if (path.isEmpty()) {
    closeNote();
    return;
  }
  const int request = ++m_documentRequest;
  onWorker(m_pool, *m_state,
           [path](WorkerState &state) -> std::expected<NoteContent, QString> {
             auto note = readOn(state, path);
             // Best effort: a failed count does not stop the open.
             if (note && state.open->state.recordOpen(path)) {
               ++note->openCount;
             }
             return note;
           })
      .then(this,
            [this, request](const std::expected<NoteContent, QString> &note) {
              if (request != m_documentRequest) {
                return;
              }
              if (!note) {
                Q_EMIT failed(note.error());
                return;
              }
              m_documentLoad = request;
              showNote(*note);
            });
}

QString Workspace::documentTitle() const { return m_note.metadata.title; }

QString Workspace::noteText() const { return m_note.text; }

const NoteContent &Workspace::note() const { return m_note; }

int Workspace::documentLoad() const { return m_documentLoad; }

QDateTime Workspace::now() const { return m_clock(); }

void Workspace::toggleTask(int line) {
  Q_EMIT aboutToChangeDocument();
  onWorker(m_pool, *m_state,
           [shown = NoteRead{.path = m_note.path,
                             .text = m_note.text,
                             .file = m_note.file,
                             .earlier = {}},
            line](WorkerState &state) { return toggleOn(state, shown, line); })
      .then(this, [this, path = m_note.path](
                      const std::expected<NoteContent, QString> &note) {
        Q_EMIT documentsChanged();
        if (!note) {
          Q_EMIT failed(note.error());
          if (path == m_note.path) {
            reloadNote(path);
          }
          return;
        }
        if (note->path == m_note.path) {
          showNote(*note);
        }
      });
}

QFuture<std::expected<std::variant<FileStamp, ConflictCopy>, QString>>
Workspace::saveNote(const NoteEdit &edit) {
  return onWorker(m_pool, *m_state,
                  [edit](WorkerState &state) { return saveOn(state, edit); })
      .then(this, [this, request = m_documentRequest,
                   repository = edit.repository](EditorSaveDone done) {
        Q_EMIT documentsChanged();
        if (done.saved) {
          Q_EMIT documentSaved(repository);
        }
        if (!done.error.isEmpty()) {
          Q_EMIT failed(done.error);
        }
        if (done.note && request == m_documentRequest &&
            done.note->path == m_note.path) {
          showNote(*done.note);
        }
        return std::move(done.saved);
      });
}

void Workspace::setEditorState(const QString &path, EditorState state) {
  onWorker(m_pool, *m_state,
           [path, state](WorkerState &worker) -> std::expected<void, QString> {
             if (!worker.open) {
               return std::unexpected(noRepository());
             }
             return worker.open->state.setEditorState(path, state);
           })
      .then(this, [this](const std::expected<void, QString> &stored) {
        if (!stored) {
          Q_EMIT failed(stored.error());
        }
      });
}

QUrl Workspace::fileUrl(const QString &path) const {
  return QUrl::fromLocalFile(rootOf(m_paths, m_repository.id).toLocalFile() +
                             u'/' + path);
}

QUrl Workspace::repositoryUrl(QUuid id) const { return rootOf(m_paths, id); }

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QString Workspace::newFileName(const QString &formatId,
                               const QString &title) const {
  const DocumentFormat *format = m_formats->format(formatId);
  if (format == nullptr) {
    return {};
  }
  const auto file = format->newFile({.title = title,
                                     .properties = &m_repository.properties,
                                     .now = m_clock(),
                                     .names = {}});
  return file ? file->fileName : QString();
}

void Workspace::refresh() {
  Q_EMIT refreshRequested();
  onWorker(m_pool, *m_state,
           [](WorkerState &state) -> std::expected<NotesChange, QString> {
             if (!state.open) {
               return std::unexpected(noRepository());
             }
             if (const auto scanned = state.open->index.scan(); !scanned) {
               return std::unexpected(scanned.error());
             }
             return NotesChange{};
           })
      .then(this, [this](const std::expected<NotesChange, QString> &change) {
        finish(change);
        if (!m_note.path.isEmpty()) {
          reloadNote(m_note.path);
        }
      });
}

void Workspace::createDocument(const NewDocument &document) {
  onWorker(m_pool, *m_state, [document](WorkerState &state) {
    return createOn(state, document);
  }).then(this, [this](const std::expected<NotesChange, QString> &change) {
    finish(change);
  });
}

QFuture<std::expected<QString, QString>>
Workspace::addFile(const QString &folder, const QString &fileName,
                   const QByteArray &bytes) {
  return onWorker(
             m_pool, *m_state,
             [folder, fileName,
              bytes](WorkerState &state) -> std::expected<QString, QString> {
               if (!state.open) {
                 return std::unexpected(noRepository());
               }
               auto path = state.open->store.create(folder, fileName, bytes);
               if (!path) {
                 return std::unexpected(path.error());
               }
               if (const auto updated = state.open->index.updateDocument(*path);
                   !updated) {
                 return std::unexpected(updated.error());
               }
               return *std::move(path);
             })
      .then(this, [this](std::expected<QString, QString> path) {
        Q_EMIT documentsChanged();
        return path;
      });
}

void Workspace::makeFolder(const QString &name) {
  onWorker(m_pool, *m_state,
           [folder = NewFolder{.parent = m_folder, .name = name}](
               WorkerState &state) -> std::expected<NotesChange, QString> {
             if (!state.open) {
               return std::unexpected(noRepository());
             }
             if (const auto made = state.open->store.makeFolder(folder);
                 !made) {
               return std::unexpected(made.error());
             }
             return NotesChange{};
           })
      .then(this, [this](const std::expected<NotesChange, QString> &change) {
        finish(change);
      });
}

void Workspace::rename(const Renaming &renaming) {
  Q_EMIT aboutToChangeDocument();
  onWorker(m_pool, *m_state, [renaming](WorkerState &state) {
    return renameOn(state, renaming);
  }).then(this, [this](const std::expected<NotesChange, QString> &change) {
    finish(change);
  });
}

void Workspace::moveToBin(const QStringList &paths) {
  Q_EMIT aboutToChangeDocument();
  onWorker(m_pool, *m_state, [paths](WorkerState &state) {
    return binOn(state, paths);
  }).then(this, [this](const std::expected<NotesChange, QString> &change) {
    finish(change);
  });
}

void Workspace::setMark(const QStringList &paths, Mark mark, bool marked) {
  Q_EMIT aboutToChangeDocument();
  onWorker(m_pool, *m_state, [paths, mark, marked](WorkerState &state) {
    return markAllOn(state, paths, mark, marked);
  }).then(this, [this](const std::expected<NotesChange, QString> &result) {
    finish(result);
  });
}

void Workspace::transfer(const Transfer &transfer) {
  Q_EMIT aboutToChangeDocument();
  onWorker(m_pool, *m_state, [transfer](WorkerState &state) {
    return transferOn(state, transfer);
  }).then(this, [this](const std::expected<NotesChange, QString> &change) {
    finish(change);
  });
}

void Workspace::restore(QUuid item) {
  onWorker(m_pool, *m_state, [item](WorkerState &state) {
    return restoreOn(state, item);
  }).then(this, [this](const std::expected<NotesChange, QString> &change) {
    finish(change);
  });
}

void Workspace::deleteForever(QUuid item) {
  onWorker(m_pool, *m_state,
           [item](WorkerState &state) -> std::expected<NotesChange, QString> {
             if (!state.open) {
               return std::unexpected(noRepository());
             }
             if (const auto deleted = state.open->bin.deleteForever(item);
                 !deleted) {
               return std::unexpected(deleted.error());
             }
             return NotesChange{};
           })
      .then(this, [this](const std::expected<NotesChange, QString> &change) {
        finish(change);
      });
}

QFuture<std::expected<FolderContent, QString>>
Workspace::listFolder(const QString &folder, DocumentOrder order) {
  return onWorker(m_pool, *m_state, [folder, order](WorkerState &state) {
    return listOn(state, folder, order);
  });
}

QFuture<std::expected<RepositorySettings, QString>>
Workspace::repositorySettings(QUuid id) {
  return onWorker(m_pool, *m_state, [id](const WorkerState &state) {
    return settingsOn(state, id);
  });
}

QFuture<std::expected<AttributeContent, QString>>
Workspace::attributes(const QStringList &keys) {
  return onWorker(m_pool, *m_state, [keys](const WorkerState &state) {
    return attributesOn(state, keys);
  });
}

QFuture<std::expected<QList<IndexedDocument>, QString>>
Workspace::recentNotes(int count) {
  return onWorker(m_pool, *m_state, [count](const WorkerState &state) {
    return recentOn(state, count);
  });
}

QFuture<std::expected<QList<IndexedDocument>, QString>>
Workspace::bookmarkedNotes() {
  return onWorker(m_pool, *m_state,
                  [](const WorkerState &state)
                      -> std::expected<QList<IndexedDocument>, QString> {
                    if (!state.open) {
                      return std::unexpected(noRepository());
                    }
                    return state.open->index.bookmarkedNotes();
                  });
}

QFuture<std::expected<QList<IndexedDocument>, QString>>
Workspace::backlinks(const QString &path) {
  return onWorker(m_pool, *m_state,
                  [path](const WorkerState &state)
                      -> std::expected<QList<IndexedDocument>, QString> {
                    if (!state.open) {
                      return std::unexpected(noRepository());
                    }
                    if (path.isEmpty()) {
                      return QList<IndexedDocument>();
                    }
                    return state.open->index.backlinks(path);
                  });
}

QFuture<std::expected<QList<BinItem>, QString>> Workspace::binItems() {
  return onWorker(
      m_pool, *m_state,
      [](const WorkerState &state) -> std::expected<QList<BinItem>, QString> {
        if (!state.open) {
          return std::unexpected(noRepository());
        }
        return state.open->bin.items();
      });
}

QFuture<std::expected<QList<IndexedDocument>, QString>> Workspace::allNotes() {
  return onWorker(m_pool, *m_state,
                  [](const WorkerState &state)
                      -> std::expected<QList<IndexedDocument>, QString> {
                    if (!state.open) {
                      return std::unexpected(noRepository());
                    }
                    return state.open->index.allDocuments();
                  });
}

QFuture<std::expected<QList<SshKey>, QString>> Workspace::sshKeys() {
  return onWorker(m_pool, *m_state, [](const WorkerState &state) {
    return KeyManager::load(state.paths);
  });
}

QFuture<std::expected<QList<SshKey>, QString>>
Workspace::addSshKey(const SshKey &key) {
  return onWorker(m_pool, *m_state, [key](const WorkerState &state) {
    return KeyManager::add(state.paths, key);
  });
}

QFuture<std::expected<QList<SshKey>, QString>>
Workspace::removeSshKey(QUuid id) {
  return onWorker(m_pool, *m_state, [id](const WorkerState &state) {
    return KeyManager::remove(state.paths, id);
  });
}

QFuture<std::expected<QList<HostKey>, QString>> Workspace::knownHosts() {
  return onWorker(m_pool, *m_state, [](const WorkerState &state) {
    return KnownHosts(state.paths).keys();
  });
}

QFuture<std::expected<QList<HostKey>, QString>>
Workspace::removeKnownHost(const QString &host) {
  return onWorker(m_pool, *m_state, [host](const WorkerState &state) {
    KnownHosts hosts(state.paths);
    return hosts.remove(host).and_then([&hosts] { return hosts.keys(); });
  });
}

QFuture<std::expected<QList<SearchResult>, QString>>
Workspace::search(const NoteSearch &search) {
  return onWorker(m_pool, *m_state,
                  [search](const WorkerState &state)
                      -> std::expected<QList<SearchResult>, QString> {
                    if (!state.open) {
                      return std::unexpected(noRepository());
                    }
                    const auto query =
                        SearchQuery::parse(search.text, search.filters);
                    if (!query) {
                      return std::unexpected(query.error());
                    }
                    const auto openCounts = state.open->state.openCounts();
                    if (!openCounts) {
                      return std::unexpected(openCounts.error());
                    }
                    return state.open->index.search(*query, search.folder,
                                                    search.order, *openCounts);
                  });
}

QFuture<std::expected<QStringList, QString>>
Workspace::foldersOf(QUuid repository) {
  return onWorker(m_pool, *m_state, [repository](const WorkerState &state) {
    return foldersOn(state, repository);
  });
}

void Workspace::start() {
  onWorker(m_pool, *m_state, [](WorkerState &state) {
    return startOn(state);
  }).then(this, [this](const WorkerView &view) { show(view); });
}

void Workspace::showNote(const NoteContent &note) {
  m_note = note;
  Q_EMIT documentChanged();
}

void Workspace::closeNote() {
  ++m_documentRequest;
  if (!m_note.path.isEmpty()) {
    m_documentLoad = m_documentRequest;
    showNote({});
  }
}

void Workspace::reloadNote(const QString &path) {
  onWorker(m_pool, *m_state,
           [path](WorkerState &state)
               -> std::expected<std::optional<NoteContent>, QString> {
             const bool gone =
                 state.open &&
                 !StorageKit::File(StorageKit::Dir(state.open->root), path)
                      .fileInfo()
                      .isFile();
             if (gone) {
               return std::nullopt;
             }
             return readOn(state, path);
           })
      .then(
          this,
          [this, path](
              const std::expected<std::optional<NoteContent>, QString> &note) {
            // The pane moved on to another note meanwhile.
            if (!note || path != m_note.path) {
              return;
            }
            if (!*note) {
              closeNote();
              return;
            }
            showNote(**note);
          });
}

void Workspace::finish(const std::expected<NotesChange, QString> &change) {
  Q_EMIT documentsChanged();
  Q_EMIT binChanged();
  if (!change) {
    Q_EMIT failed(change.error());
    return;
  }
  for (const PathChange &moved : change->moved) {
    const QString note = pathAfter(m_note.path, moved);
    if (note != m_note.path) {
      m_note.path = note;
      Q_EMIT documentChanged();
      reloadNote(note);
    }
  }
  if (std::ranges::any_of(change->removed, [this](const QString &path) {
        return !m_note.path.isEmpty() && isWithin(m_note.path, path);
      })) {
    closeNote();
  }
  if (!change->changed.isEmpty() && change->changed == m_note.path) {
    reloadNote(m_note.path);
  }
  if (!change->created.isEmpty()) {
    setDocumentPath(change->created);
  }
}

void Workspace::show(const WorkerView &view) {
  m_repositories = view.repositories;
  m_startRepository = view.start;
  Q_EMIT repositoriesChanged();
  const bool switched = view.open.id != m_repository.id;
  if (view.open != m_repository) {
    const bool expiry = view.open.properties.binExpiryDays !=
                        m_repository.properties.binExpiryDays;
    m_repository = view.open;
    Q_EMIT repositoryChanged();
    if (expiry) {
      Q_EMIT binExpiryDaysChanged();
    }
  }
  if (switched) {
    setFolder({});
    closeNote();
  }
  if (view.reopened) {
    Q_EMIT documentsChanged();
  }
  if (!view.error.isEmpty()) {
    Q_EMIT failed(view.error);
  }
  if (!view.note.isEmpty()) {
    setDocumentPath(view.note);
  }
}
