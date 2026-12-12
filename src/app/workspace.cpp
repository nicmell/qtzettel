#include "workspace.h"

#include "apppaths.h"
#include "filenames.h"
#include "fileoperations.h"
#include "localstate.h"
#include "notestore.h"
#include "recyclebin.h"
#include "repositoryconfig.h"
#include "repositoryregistry.h"

#include <StorageKit/FileInfo.h>

#include <QCollator>
#include <QDir>
#include <QUrl>
#include <QtConcurrentRun>

#include <algorithm>
#include <optional>
#include <tuple>
#include <utility>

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

std::expected<Repository, QString> startOn(WorkerState &state) {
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
  Repository repository = startRepositoryOf(*state.registry);
  auto open = openRepository(state, repository);
  if (!open) {
    return std::unexpected(open.error());
  }
  state.open.emplace(std::move(*open));
  return repository;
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

} // namespace

Workspace::Workspace(const QString &dataFolder, Clock clock, QObject *parent)
    : QObject(parent), m_paths(dataFolder),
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
  return m_repository.id.isNull()
             ? QString()
             : m_repository.id.toString(QUuid::WithoutBraces);
}

QString Workspace::repositoryTitle() const { return m_repository.title; }

QString Workspace::folder() const { return m_folder; }

QString Workspace::notePath() const { return m_note.path; }

QString Workspace::noteTitle() const { return m_note.title; }

QString Workspace::noteText() const { return m_note.text; }

QUrl Workspace::fileUrl(const QString &path) const {
  return QUrl::fromLocalFile(rootOf(m_paths, m_repository.id).toLocalFile() +
                             u'/' + path);
}

void Workspace::setFolder(const QString &folder) {
  if (folder == m_folder) {
    return;
  }
  m_folder = folder;
  Q_EMIT folderChanged();
}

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

void Workspace::refresh() {
  onWorker(m_pool, *m_state,
           [path = m_note.path](
               WorkerState &state) -> std::expected<NoteContent, QString> {
             if (!state.open) {
               return std::unexpected(noRepository());
             }
             if (const auto scanned = state.open->index.scan(); !scanned) {
               return std::unexpected(scanned.error());
             }
             return path.isEmpty() ? NoteContent() : readOn(state, path);
           })
      .then(this, [this](const std::expected<NoteContent, QString> &note) {
        Q_EMIT notesChanged();
        if (!note) {
          Q_EMIT failed(note.error());
          return;
        }
        if (note->path == m_note.path) {
          showNote(*note);
        }
      });
}

QFuture<std::expected<FolderContent, QString>>
Workspace::listFolder(const QString &folder, NoteOrder order) {
  return onWorker(m_pool, *m_state, [folder, order](WorkerState &state) {
    return listOn(state, folder, order);
  });
}

void Workspace::start() {
  onWorker(m_pool, *m_state, [](WorkerState &state) {
    return startOn(state);
  }).then(this, [this](const std::expected<Repository, QString> &started) {
    if (!started) {
      Q_EMIT failed(started.error());
      return;
    }
    m_repository = *started;
    Q_EMIT repositoryChanged();
  });
}

void Workspace::showNote(const NoteContent &note) {
  m_note = note;
  Q_EMIT noteChanged();
}
