#include "workspace.h"

#include "apppaths.h"
#include "filenames.h"
#include "fileoperations.h"
#include "localstate.h"
#include "notestore.h"
#include "recyclebin.h"
#include "repositoryconfig.h"
#include "repositoryregistry.h"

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

} // namespace

struct WorkerState {
  AppPaths paths;
  Clock clock;
  std::optional<RepositoryRegistry> registry;
  std::optional<OpenRepository> open;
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
                          .repositories = state.registry->repositories()};
}

// REPO-06: the start repository, or else the first visible one.
const Repository &startRepositoryOf(const RepositoryRegistry &registry) {
  const QList<Repository> &repositories = registry.repositories();
  if (const auto start = registry.startRepository()) {
    const auto found = std::ranges::find(repositories, *start, &Repository::id);
    if (found != repositories.cend()) {
      return *found;
    }
  }
  const auto visible =
      std::ranges::find(repositories, false, &Repository::hidden);
  return visible != repositories.cend() ? *visible : repositories.constFirst();
}

std::expected<OpenedRepository, QString> startOn(WorkerState &state) {
  if (!QDir().mkpath(state.paths.baseUrl().toLocalFile())) {
    return std::unexpected(Workspace::tr("Could not make the data folder %1")
                               .arg(state.paths.baseUrl().toLocalFile()));
  }
  auto registry = RepositoryRegistry::load(state.paths);
  if (!registry) {
    return std::unexpected(registry.error());
  }
  // GEN-10
  if (registry->repositories().isEmpty()) {
    if (const auto first = registry->makeFirstRepository(); !first) {
      return std::unexpected(first.error());
    }
  }
  state.registry = std::move(*registry);
  return switchOn(state, startRepositoryOf(*state.registry));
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

std::expected<NoteContent, QString> readOn(const WorkerState &state,
                                           const QString &path) {
  if (!state.open) {
    return std::unexpected(noRepository());
  }
  const auto note = state.open->store.read(path);
  if (!note) {
    return std::unexpected(note.error());
  }
  const auto indexed = state.open->index.noteAt(path);
  if (!indexed) {
    return std::unexpected(indexed.error());
  }
  return NoteContent{
      .path = path,
      .title = *indexed ? (*indexed)->title
                        : FileNames::stemOf(nameOf(path)).toString(),
      .text = note->text,
  };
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
  return NotesChange{.created = *path, .moved = {}, .removed = {}};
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
  return NotesChange{.created = {}, .moved = {change}, .removed = {}};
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
  return NotesChange{.created = {}, .moved = {}, .removed = paths};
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
  return NotesChange{};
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
                          .repositories = state.registry->repositories()};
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
                                                    .open = std::nullopt})) {
  m_pool.setMaxThreadCount(1);
  m_pool.setExpiryTimeout(-1);
  start();
}

Workspace::~Workspace() {
  // The connections of SQLite close on the thread that opened them.
  onWorker(m_pool, *m_state, [](WorkerState &state) {
    state.open.reset();
    state.registry.reset();
  }).waitForFinished();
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
             if (note) {
               std::ignore = state.open->state.recordOpen(path);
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

QString Workspace::noteTitle() const { return m_note.title; }

QString Workspace::noteText() const { return m_note.text; }

QUrl Workspace::fileUrl(const QString &path) const {
  return QUrl::fromLocalFile(rootOf(m_paths, m_repository.id).toLocalFile() +
                             u'/' + path);
}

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
  onWorker(m_pool, *m_state,
           [note = NewNote{.folder = m_folder, .title = title}](
               WorkerState &state) { return createOn(state, note); })
      .then(this, [this](const std::expected<NotesChange, QString> &change) {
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
  onWorker(m_pool, *m_state, [path](const WorkerState &state) {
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
  if (!change->created.isEmpty()) {
    setNotePath(change->created);
  }
}

void Workspace::showRepository(const OpenedRepository &opened) {
  m_repositories = opened.repositories;
  m_repository = opened.repository;
  Q_EMIT repositoriesChanged();
  Q_EMIT repositoryChanged();
  setFolder({});
  if (!m_note.path.isEmpty()) {
    showNote({});
  }
}
