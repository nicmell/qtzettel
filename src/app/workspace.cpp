#include "workspace.h"

#include "apppaths.h"
#include "filenames.h"
#include "fileoperations.h"
#include "htmlentities.h"
#include "localstate.h"
#include "notemetadata.h"
#include "notestore.h"
#include "recyclebin.h"
#include "repositoryconfig.h"
#include "repositoryregistry.h"
#include "tasks.h"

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
  NoteStore store;
  NoteIndex index;
  LocalState state;
  RecycleBin bin;
};

// The text and the stamp of the last read or save of the open note.
struct NoteRead {
  QString path;
  QString text;
  NoteFile file;
};

} // namespace

struct WorkerState {
  AppPaths paths;
  Clock clock;
  std::optional<RepositoryRegistry> registry;
  std::optional<OpenRepository> open;
  // A task tap saves over it.
  std::optional<NoteRead> note;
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
  auto index = NoteIndex::open(state.paths, repository, state.clock);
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
      .store = NoteStore(root, repository.properties, state.clock),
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

// Closes the open repository first, so that its connections never outlive it.
std::expected<OpenedRepository, QString>
switchOn(WorkerState &state, const Repository &repository) {
  if (!state.registry) {
    return std::unexpected(noRepository());
  }
  state.open.reset();
  auto open = openRepository(state, repository);
  if (!open) {
    return std::unexpected(open.error());
  }
  state.open.emplace(std::move(*open));
  return OpenedRepository{.repository = repository,
                          .repositories = state.registry->repositories(),
                          .start = state.registry->startRepository(),
                          .note = {}};
}

// The repository and the note that the app opens at start.
struct StartChoice {
  Repository repository;
  QString note;
};

// REPO-06: the visible repository with the note opened last, and that note.
std::expected<std::optional<StartChoice>, QString>
lastOpenedNote(const WorkerState &state, const RepositoryRegistry &registry) {
  std::optional<StartChoice> choice;
  QDateTime latest;
  for (const Repository &repository : registry.repositories()) {
    if (repository.hidden) {
      continue;
    }
    // Each state closes on this thread at the end of its turn.
    const auto local =
        LocalState::open(state.paths, repository.id, state.clock);
    if (!local) {
      return std::unexpected(local.error());
    }
    const auto last = local->lastOpen();
    if (!last) {
      return std::unexpected(last.error());
    }
    if (*last && (!choice || (*last)->time > latest)) {
      choice = StartChoice{.repository = repository, .note = (*last)->path};
      latest = (*last)->time;
    }
  }
  return choice;
}

// REPO-06: the start repository, or else the note opened last, or else the
// first visible repository.
std::expected<StartChoice, QString>
startChoiceOf(const WorkerState &state, const RepositoryRegistry &registry) {
  const QList<Repository> &repositories = registry.repositories();
  if (const auto start = registry.startRepository()) {
    const auto found = std::ranges::find(repositories, *start, &Repository::id);
    if (found != repositories.cend()) {
      return StartChoice{.repository = *found, .note = {}};
    }
  }
  const auto last = lastOpenedNote(state, registry);
  if (!last) {
    return std::unexpected(last.error());
  }
  if (*last) {
    return **last;
  }
  const auto visible =
      std::ranges::find(repositories, false, &Repository::hidden);
  return StartChoice{.repository = visible != repositories.cend()
                                       ? *visible
                                       : repositories.constFirst(),
                     .note = {}};
}

std::expected<OpenedRepository, QString> startOn(WorkerState &state) {
  if (!QDir().mkpath(state.paths.baseUrl().toLocalFile())) {
    return std::unexpected(Workspace::tr("Could not make the data folder %1")
                               .arg(state.paths.baseUrl().toLocalFile()));
  }
  auto loaded = RepositoryRegistry::load(state.paths);
  if (!loaded) {
    return std::unexpected(loaded.error());
  }
  RepositoryRegistry &registry = state.registry.emplace(std::move(*loaded));
  std::optional<NoteLocation> introduction;
  // GEN-10
  if (registry.repositories().isEmpty()) {
    auto first = registry.makeFirstRepository();
    if (!first) {
      return std::unexpected(first.error());
    }
    introduction = *std::move(first);
  }
  auto choice =
      introduction
          ? StartChoice{.repository = registry.repositories().constFirst(),
                        .note = introduction->path}
          : startChoiceOf(state, registry);
  if (!choice) {
    return std::unexpected(choice.error());
  }
  auto opened = switchOn(state, choice->repository);
  if (opened) {
    opened->note = choice->note;
  }
  return opened;
}

RegistryChange registryChangeOf(const RepositoryRegistry &registry) {
  return {.repositories = registry.repositories(),
          .start = registry.startRepository(),
          .reopened = std::nullopt};
}

template <typename Change>
std::expected<RegistryChange, QString> changeRegistryOn(WorkerState &state,
                                                        Change change) {
  if (!state.registry) {
    return std::unexpected(noRepository());
  }
  if (const auto changed = change(*state.registry); !changed) {
    return std::unexpected(changed.error());
  }
  return registryChangeOf(*state.registry);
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

std::expected<RegistryChange, QString>
saveRepositoryOn(WorkerState &state, const RepositorySettings &settings) {
  if (!state.registry) {
    return std::unexpected(noRepository());
  }
  RepositoryRegistry &registry = *state.registry;
  QUuid id = settings.id;
  if (id.isNull()) {
    const auto created = registry.create(settings.title);
    if (!created) {
      return std::unexpected(created.error());
    }
    id = created->id;
  } else if (const auto renamed = registry.rename(id, settings.title);
             !renamed) {
    return std::unexpected(renamed.error());
  }
  if (const auto set = registry.setProperties(id, settings.properties); !set) {
    return std::unexpected(set.error());
  }
  if (const auto saved = saveConfigurationOn(state, id, settings); !saved) {
    return std::unexpected(saved.error());
  }
  RegistryChange change = registryChangeOf(registry);
  if (state.open && state.open->repository.id == id) {
    const auto repository = repositoryWithId(state, id);
    if (!repository) {
      return std::unexpected(repository.error());
    }
    const auto reopened = switchOn(state, *repository);
    if (!reopened) {
      return std::unexpected(reopened.error());
    }
    change.reopened = reopened->repository;
  }
  return change;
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
  const NoteIndex &index = state.open->index;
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

std::expected<QList<IndexedNote>, QString> recentOn(const WorkerState &state,
                                                    int count) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  const auto paths = state.open->state.recentNotes(count);
  if (!paths) {
    return std::unexpected(paths.error());
  }
  QList<IndexedNote> notes;
  notes.reserve(paths->size());
  for (const QString &path : *paths) {
    const auto note = state.open->index.noteAt(path);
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
listOn(const WorkerState &state, const QString &folder, NoteOrder order) {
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
  auto notes = open.index.notesIn(folder, order, *openCounts);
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
    } else if (!FileNames::isNoteName(item.name)) {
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

QStringList fileNamesIn(const NoteStore &store, const QString &folder) {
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

QHash<QString, QString> imageFilesOf(const NoteStore &store,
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

// A read of the note that is open or that opens.
std::expected<NoteContent, QString> readOn(WorkerState &state,
                                           const QString &path) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  const OpenRepository &open = *state.open;
  auto note = open.store.read(path);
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
  };
  content.metadata =
      readMetadata({.fileName = nameOf(path),
                    .modified = content.file.stamp.modified,
                    .text = content.text},
                   *config, open.repository.properties.titleSource);
  content.images = imageFilesOf(open.store, path, content.metadata.images);
  state.note =
      NoteRead{.path = path, .text = content.text, .file = content.file};
  return content;
}

std::expected<NoteContent, QString> toggleOn(WorkerState &state,
                                             const QString &path, int line) {
  if (!state.open || !state.note || state.note->path != path) {
    return std::unexpected(Workspace::tr("The note %1 is not open").arg(path));
  }
  OpenRepository &open = *state.open;
  const std::optional<QString> text = withTaskToggled(state.note->text, line);
  if (!text) {
    return std::unexpected(Workspace::tr("Line %1 of %2 holds no task")
                               .arg(QString::number(line + 1), path));
  }
  const auto saved = open.store.save(path, *text, state.note->file);
  if (!saved) {
    return std::unexpected(saved.error());
  }
  if (const auto *copy = std::get_if<ConflictCopy>(&*saved)) {
    // Best effort: the next scan finds the copy too.
    std::ignore = open.index.updateNote(copy->path);
    return std::unexpected(
        Workspace::tr("%1 changed outside the app, so the tap went to %2")
            .arg(path, copy->path));
  }
  if (const auto updated = open.index.updateNote(path); !updated) {
    return std::unexpected(updated.error());
  }
  return readOn(state, path);
}

std::expected<NotesChange, QString> createOn(WorkerState &state,
                                             const NewNote &note) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  auto path = state.open->store.createNote(note);
  if (!path) {
    return std::unexpected(path.error());
  }
  if (const auto updated = state.open->index.updateNote(*path); !updated) {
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
  if (const auto moved = open.state.move(change); !moved) {
    return std::unexpected(moved.error());
  }
  if (folder) {
    if (const auto scanned = open.index.scan(); !scanned) {
      return std::unexpected(scanned.error());
    }
  } else {
    for (const QString &path : {change.from, change.to}) {
      if (const auto updated = open.index.updateNote(path); !updated) {
        return std::unexpected(updated.error());
      }
    }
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

std::expected<void, QString> changeOn(OpenRepository &open, const QString &path,
                                      const FrontmatterChange &change) {
  const auto note = open.store.read(path);
  if (!note) {
    return std::unexpected(note.error());
  }
  const auto text = Frontmatter::withValue(note->text, change);
  if (!text) {
    return std::unexpected(text.error());
  }
  const auto saved = open.store.save(path, *text, note->file);
  if (!saved) {
    return std::unexpected(saved.error());
  }
  if (const auto *copy = std::get_if<ConflictCopy>(&*saved)) {
    return std::unexpected(
        Workspace::tr("%1 changed during the change, which went to %2")
            .arg(path, copy->path));
  }
  return open.index.updateNote(path);
}

std::expected<NotesChange, QString>
changeAllOn(WorkerState &state, const QStringList &paths,
            const FrontmatterChange &change) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  for (const QString &path : paths) {
    if (const auto changed = changeOn(*state.open, path, change); !changed) {
      return std::unexpected(changed.error());
    }
  }
  // The open note shows its change, and a task tap saves over it.
  NotesChange done;
  if (state.note && paths.contains(state.note->path)) {
    done.changed = state.note->path;
    if (auto read = state.open->store.read(state.note->path)) {
      state.note->text = std::move(read->text);
      state.note->file = read->file;
    }
  }
  return done;
}

std::expected<QStringList, QString> transferInto(const WorkerState &state,
                                                 OpenRepository &open,
                                                 const Transfer &transfer) {
  NoteStore &source = open.store;
  if (transfer.repository == open.repository.id) {
    return transfer.mode == Transfer::Mode::Copy
               ? source.copy(transfer.paths, source, transfer.folder)
               : source.move(transfer.paths, source, transfer.folder);
  }
  const auto target = repositoryWithId(state, transfer.repository);
  if (!target) {
    return std::unexpected(target.error());
  }
  NoteStore store(rootOf(state.paths, target->id), target->properties,
                  state.clock);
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

std::expected<OpenedRepository, QString> expiryOn(WorkerState &state,
                                                  int days) {
  if (!state.open || !state.registry) {
    return std::unexpected(noRepository());
  }
  OpenRepository &open = *state.open;
  RepositoryProperties properties = open.repository.properties;
  properties.binExpiryDays = days;
  if (const auto set =
          state.registry->setProperties(open.repository.id, properties);
      !set) {
    return std::unexpected(set.error());
  }
  open.repository.properties = properties;
  open.bin = RecycleBin(state.paths, open.repository.id, days, state.clock);
  if (const auto expired = open.bin.deleteExpired(); !expired) {
    return std::unexpected(expired.error());
  }
  return OpenedRepository{.repository = open.repository,
                          .repositories = state.registry->repositories(),
                          .start = state.registry->startRepository(),
                          .note = {}};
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
  const NoteStore store(root, repository->properties, state.clock);
  QStringList folders{QString()};
  for (qsizetype next = 0; next < folders.size(); ++next) {
    const auto entries = store.list(folders.at(next));
    if (!entries) {
      return std::unexpected(entries.error());
    }
    for (const StorageKit::FileInfo &entry : *entries) {
      const QString path = pathIn(folders.at(next), entry.fileName());
      if (entry.isDir() && !config->isExcluded(path)) {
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

bool isWithin(const QString &path, const QString &item) {
  return path == item || path.startsWith(item + u'/');
}

} // namespace

Workspace::Workspace(const QString &dataFolder, Clock clock, QObject *parent)
    : QObject(parent), m_paths(dataFolder), m_clock(clock),
      m_state(
          std::make_unique<WorkerState>(WorkerState{.paths = m_paths,
                                                    .clock = std::move(clock),
                                                    .registry = std::nullopt,
                                                    .open = std::nullopt,
                                                    .note = std::nullopt})) {
  m_pool.setMaxThreadCount(1);
  m_pool.setExpiryTimeout(-1);
  start();
}

Workspace::~Workspace() {
  // The connections of SQLite close on the thread that opened them, after the
  // tasks before. QFuture::waitForFinished() runs a task that has not started
  // on the calling thread.
  std::ignore = onWorker(m_pool, *m_state, [](WorkerState &state) {
    state.open.reset();
    state.registry.reset();
  });
  m_pool.waitForDone();
}

QString Workspace::repositoryId() const {
  return m_repository.id.isNull() ? QString() : idText(m_repository.id);
}

void Workspace::setRepositoryId(const QString &id) {
  const QUuid repository = QUuid::fromString(id);
  if (repository == m_repository.id) {
    return;
  }
  onWorker(m_pool, *m_state,
           [repository](
               WorkerState &state) -> std::expected<OpenedRepository, QString> {
             const auto found = repositoryWithId(state, repository);
             if (!found) {
               return std::unexpected(found.error());
             }
             return switchOn(state, *found);
           })
      .then(this,
            [this](const std::expected<OpenedRepository, QString> &opened) {
              if (!opened) {
                Q_EMIT failed(opened.error());
                return;
              }
              showRepository(*opened);
            });
}

QString Workspace::repositoryTitle() const { return m_repository.title; }

int Workspace::binExpiryDays() const {
  return m_repository.properties.binExpiryDays;
}

void Workspace::setBinExpiryDays(int days) {
  if (days == binExpiryDays()) {
    return;
  }
  onWorker(m_pool, *m_state,
           [days](WorkerState &state) { return expiryOn(state, days); })
      .then(this,
            [this](const std::expected<OpenedRepository, QString> &changed) {
              if (!changed) {
                Q_EMIT failed(changed.error());
                return;
              }
              m_repository = changed->repository;
              m_repositories = changed->repositories;
              Q_EMIT repositoryChanged();
              Q_EMIT repositoriesChanged();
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
  }).then(this, [this](const std::expected<RegistryChange, QString> &change) {
    showRegistry(change);
  });
}

void Workspace::createRepositoryAtOnce() {
  onWorker(m_pool, *m_state, [](WorkerState &state) {
    return changeRegistryOn(state, [](RepositoryRegistry &registry) {
      return registry.createAtOnce();
    });
  }).then(this, [this](const std::expected<RegistryChange, QString> &change) {
    showRegistry(change);
  });
}

void Workspace::setRepositoryHidden(QUuid id, bool hidden) {
  onWorker(m_pool, *m_state, [id, hidden](WorkerState &state) {
    return changeRegistryOn(state, [id, hidden](RepositoryRegistry &registry) {
      return registry.setHidden(id, hidden);
    });
  }).then(this, [this](const std::expected<RegistryChange, QString> &change) {
    showRegistry(change);
  });
}

void Workspace::moveRepository(QUuid id, int offset) {
  onWorker(m_pool, *m_state, [id, offset](WorkerState &state) {
    return changeRegistryOn(state, [id, offset](RepositoryRegistry &registry) {
      return registry.reorder(
          orderAfterMove(registry.repositories(), id, offset));
    });
  }).then(this, [this](const std::expected<RegistryChange, QString> &change) {
    showRegistry(change);
  });
}

QFuture<std::expected<void, QString>>
Workspace::saveRepository(const RepositorySettings &settings) {
  return onWorker(m_pool, *m_state,
                  [settings](WorkerState &state) {
                    return saveRepositoryOn(state, settings);
                  })
      .then(this,
            [this](const std::expected<RegistryChange, QString> &change)
                -> std::expected<void, QString> {
              showRegistry(change);
              if (!change) {
                return std::unexpected(change.error());
              }
              return {};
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

QString Workspace::notePath() const { return m_note.path; }

void Workspace::setNotePath(const QString &path) {
  if (path.isEmpty()) {
    showNote({});
    return;
  }
  onWorker(m_pool, *m_state,
           [path](WorkerState &state) -> std::expected<NoteContent, QString> {
             auto note = readOn(state, path);
             // Best effort: a failed count does not stop the open.
             if (note && state.open->state.recordOpen(path)) {
               ++note->openCount;
             }
             return note;
           })
      .then(this, [this](const std::expected<NoteContent, QString> &note) {
        if (!note) {
          Q_EMIT failed(note.error());
          return;
        }
        showNote(*note);
      });
}

QString Workspace::noteTitle() const { return m_note.metadata.title; }

QString Workspace::noteText() const { return m_note.text; }

const NoteContent &Workspace::note() const { return m_note; }

QDateTime Workspace::now() const { return m_clock(); }

void Workspace::toggleTask(int line) {
  onWorker(m_pool, *m_state,
           [path = m_note.path, line](WorkerState &state) {
             return toggleOn(state, path, line);
           })
      .then(this, [this, path = m_note.path](
                      const std::expected<NoteContent, QString> &note) {
        Q_EMIT notesChanged();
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

QUrl Workspace::fileUrl(const QString &path) const {
  return QUrl::fromLocalFile(rootOf(m_paths, m_repository.id).toLocalFile() +
                             u'/' + path);
}

QUrl Workspace::repositoryUrl(QUuid id) const { return rootOf(m_paths, id); }

QString Workspace::newNoteName(const QString &title) const {
  return FileNames::newNoteName(title, m_repository.properties, m_clock())
      .fileName;
}

void Workspace::refresh() {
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

void Workspace::createNote(const QString &title) {
  createNote(NewNote{.folder = m_folder, .title = title});
}

void Workspace::createNote(const NewNote &note) {
  onWorker(m_pool, *m_state, [note](WorkerState &state) {
    return createOn(state, note);
  }).then(this, [this](const std::expected<NotesChange, QString> &change) {
    finish(change);
  });
}

void Workspace::createFleetingNote() {
  onWorker(m_pool, *m_state, [folder = m_folder](WorkerState &state) {
    const bool dated =
        state.open && !state.open->repository.properties.dateFormat.isEmpty();
    return createOn(
        state, {.folder = folder,
                .title = dated ? QString()
                               : state.clock().toString(u"yyyyMMddHHmmss")});
  }).then(this, [this](const std::expected<NotesChange, QString> &change) {
    finish(change);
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
  onWorker(m_pool, *m_state, [renaming](WorkerState &state) {
    return renameOn(state, renaming);
  }).then(this, [this](const std::expected<NotesChange, QString> &change) {
    finish(change);
  });
}

void Workspace::moveToBin(const QStringList &paths) {
  onWorker(m_pool, *m_state, [paths](WorkerState &state) {
    return binOn(state, paths);
  }).then(this, [this](const std::expected<NotesChange, QString> &change) {
    finish(change);
  });
}

void Workspace::changeFrontmatter(const QStringList &paths,
                                  const FrontmatterChange &change) {
  onWorker(m_pool, *m_state, [paths, change](WorkerState &state) {
    return changeAllOn(state, paths, change);
  }).then(this, [this](const std::expected<NotesChange, QString> &result) {
    finish(result);
  });
}

void Workspace::transfer(const Transfer &transfer) {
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
Workspace::listFolder(const QString &folder, NoteOrder order) {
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

QFuture<std::expected<QList<IndexedNote>, QString>>
Workspace::recentNotes(int count) {
  return onWorker(m_pool, *m_state, [count](const WorkerState &state) {
    return recentOn(state, count);
  });
}

QFuture<std::expected<QList<IndexedNote>, QString>>
Workspace::bookmarkedNotes() {
  return onWorker(m_pool, *m_state,
                  [](const WorkerState &state)
                      -> std::expected<QList<IndexedNote>, QString> {
                    if (!state.open) {
                      return std::unexpected(noRepository());
                    }
                    return state.open->index.bookmarkedNotes();
                  });
}

QFuture<std::expected<QList<IndexedNote>, QString>>
Workspace::backlinks(const QString &path) {
  return onWorker(m_pool, *m_state,
                  [path](const WorkerState &state)
                      -> std::expected<QList<IndexedNote>, QString> {
                    if (!state.open) {
                      return std::unexpected(noRepository());
                    }
                    if (path.isEmpty()) {
                      return QList<IndexedNote>();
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

QFuture<std::expected<QStringList, QString>>
Workspace::foldersOf(QUuid repository) {
  return onWorker(m_pool, *m_state, [repository](const WorkerState &state) {
    return foldersOn(state, repository);
  });
}

void Workspace::start() {
  onWorker(m_pool, *m_state, [](WorkerState &state) { return startOn(state); })
      .then(this,
            [this](const std::expected<OpenedRepository, QString> &started) {
              if (!started) {
                Q_EMIT failed(started.error());
                return;
              }
              showRepository(*started);
            });
}

void Workspace::showNote(const NoteContent &note) {
  m_note = note;
  Q_EMIT noteChanged();
}

void Workspace::reloadNote(const QString &path) {
  onWorker(m_pool, *m_state, [path](WorkerState &state) {
    return readOn(state, path);
  }).then(this, [this](const std::expected<NoteContent, QString> &note) {
    // The pane moved on to another note meanwhile.
    if (!note || note->path != m_note.path) {
      return;
    }
    showNote(*note);
  });
}

void Workspace::finish(const std::expected<NotesChange, QString> &change) {
  Q_EMIT notesChanged();
  Q_EMIT binChanged();
  if (!change) {
    Q_EMIT failed(change.error());
    return;
  }
  for (const PathChange &moved : change->moved) {
    const QString note = pathAfter(m_note.path, moved);
    if (note != m_note.path) {
      m_note.path = note;
      Q_EMIT noteChanged();
      reloadNote(note);
    }
  }
  if (std::ranges::any_of(change->removed, [this](const QString &path) {
        return !m_note.path.isEmpty() && isWithin(m_note.path, path);
      })) {
    showNote({});
  }
  if (!change->changed.isEmpty() && change->changed == m_note.path) {
    reloadNote(m_note.path);
  }
  if (!change->created.isEmpty()) {
    setNotePath(change->created);
  }
}

void Workspace::showRepository(const OpenedRepository &opened) {
  m_repositories = opened.repositories;
  m_startRepository = opened.start;
  m_repository = opened.repository;
  Q_EMIT repositoriesChanged();
  Q_EMIT repositoryChanged();
  setFolder({});
  if (!m_note.path.isEmpty()) {
    showNote({});
  }
  if (!opened.note.isEmpty()) {
    setNotePath(opened.note);
  }
}

void Workspace::showRegistry(
    const std::expected<RegistryChange, QString> &change) {
  if (!change) {
    Q_EMIT failed(change.error());
    return;
  }
  m_repositories = change->repositories;
  m_startRepository = change->start;
  Q_EMIT repositoriesChanged();
  if (change->reopened) {
    m_repository = *change->reopened;
    Q_EMIT repositoryChanged();
    Q_EMIT notesChanged();
  }
}
