#include "syncservice.h"

#include "apppaths.h"
#include "githubclient.h"
#include "keymanager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QSemaphore>
#include <QtConcurrentRun>

#include <git2/common.h>

#include <algorithm>
#include <chrono>
#include <optional>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// How often a transfer that waits for the answer about a host key looks at
// its cancel.
constexpr std::chrono::milliseconds answerPoll{100};

QString kindText(GitChangeKind kind) {
  switch (kind) {
  case GitChangeKind::Added:
    return u"added"_s;
  case GitChangeKind::Deleted:
    return u"deleted"_s;
  case GitChangeKind::Modified:
    return u"modified"_s;
  }
  return {};
}

QString logLine(const QDateTime &time, const QString &action,
                const QString &detail) {
  return time.toString(Qt::ISODate) + u'\t' + action + u'\t' + detail;
}

QStringList changeLines(const QDateTime &time,
                        const QList<GitFileChange> &committed,
                        const QStringList &merged,
                        const QList<GitFileChange> &received) {
  QStringList lines;
  lines.reserve(committed.size() + merged.size() + received.size());
  for (const GitFileChange &change : committed) {
    lines.append(
        logLine(time, u"commit "_s + kindText(change.kind), change.path));
  }
  for (const QString &path : merged) {
    lines.append(logLine(time, u"merge"_s, path));
  }
  for (const GitFileChange &change : received) {
    lines.append(
        logLine(time, u"receive "_s + kindText(change.kind), change.path));
  }
  return lines;
}

// SYNC-10: one line for each action of the sync, with its path.
QStringList
logLinesOf(const QDateTime &time,
           const std::expected<GitSyncResult, GitSyncError> &result) {
  if (!result) {
    return changeLines(time, result.error().committed, result.error().merged,
                       result.error().received) +
           QStringList{logLine(time, u"failed"_s, result.error().message)};
  }
  if (result->blocked) {
    return {logLine(time, u"blocked"_s,
                    u"%1 of %2 tracked files are missing"_s.arg(
                        QString::number(result->guard.missing),
                        QString::number(result->guard.tracked)))};
  }
  return changeLines(time, result->committed, result->merged,
                     result->received) +
         QStringList{logLine(time, u"synced"_s, {})};
}

// One line for each path of a reset, or one line with no path.
QStringList resetLines(const QDateTime &time, const QStringList &paths) {
  if (paths.isEmpty()) {
    return {logLine(time, u"reset"_s, {})};
  }
  QStringList lines;
  lines.reserve(paths.size());
  for (const QString &path : paths) {
    lines.append(logLine(time, u"reset"_s, path));
  }
  return lines;
}

// Appends `lines` to the log at `current`. A log of maxLogSize or more
// becomes `previous` first, in place of the one there.
void appendLog(const QString &current, const QString &previous,
               const QStringList &lines) {
  if (QFileInfo(current).size() >= SyncService::maxLogSize) {
    std::ignore = QFile::remove(previous);
    std::ignore = QFile::rename(current, previous);
  }
  std::ignore = QDir().mkpath(QFileInfo(current).absolutePath());
  QFile log(current);
  if (!log.open(QIODevice::Append | QIODevice::Text)) {
    return;
  }
  // Best effort: a sync does not fail for its log.
  std::ignore = log.write((lines.join(u'\n') + u'\n').toUtf8());
}

QStringList linesOf(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }
  QStringList lines = QString::fromUtf8(file.readAll()).split(u'\n');
  if (!lines.isEmpty() && lines.constLast().isEmpty()) {
    lines.removeLast();
  }
  return lines;
}

// A line of logLine(): a time, then a tab.
bool startsAnEntry(const QString &line) {
  const qsizetype tab = line.indexOf(u'\t');
  return tab > 0 &&
         QDateTime::fromString(line.first(tab), Qt::ISODate).isValid();
}

// The entries of the log in `lines`. Any other line goes on the entry before
// it: the text of a server after a failure.
QStringList entriesOf(const QStringList &lines) {
  QStringList entries;
  entries.reserve(lines.size());
  for (const QString &line : lines) {
    if (entries.isEmpty() || startsAnEntry(line)) {
      entries.append(line);
    } else {
      entries.last() += u'\n' + line;
    }
  }
  return entries;
}

// What a sync thread does.
struct SyncJob {
  QString folder;
  QString log;
  QString oldLog;
  GitSyncOptions options;
  GitLogin login;
  std::shared_ptr<std::atomic_bool> cancel;
  std::function<void(const GitProgress &)> progress;
  std::function<std::expected<void, QString>(const HostKey &)> hostKey;
};

std::expected<GitSyncResult, GitSyncError> run(const SyncJob &job) {
  const GitTransfer transfer{.progress = job.progress,
                             .cancel = job.cancel.get(),
                             .login = job.login,
                             .hostKey = job.hostKey};
  auto repository = GitRepository::open(job.folder);
  auto result =
      repository ? repository->sync(job.options, transfer)
                 : std::unexpected(GitSyncError{.message = repository.error(),
                                                .committed = {},
                                                .merged = {},
                                                .received = {}});
  if (!job.cancel->load()) {
    appendLog(job.log, job.oldLog, logLinesOf(job.options.now, result));
  }
  return result;
}

} // namespace

struct SyncService::Slot {
  Repository repository;
  SyncState state = SyncState::Idle;
  // Queued or running.
  bool busy = false;
  // The trigger of a request during the run, which runs after it.
  std::optional<SyncTrigger> again;
  // The list of repositories no longer has it.
  bool removed = false;
  GitGuard guard;
  QString error;
  std::unique_ptr<Timer> saveTimer;
  std::unique_ptr<Timer> scheduleTimer;
  std::shared_ptr<std::atomic_bool> cancel =
      std::make_shared<std::atomic_bool>(false);
};

SyncService::SyncService(SyncContext context, QObject *parent)
    : QObject(parent), m_context(std::move(context)) {
  // D20: libgit2 reads the known hosts of the app, and not the ones of the
  // user, to choose the type of the host key. It changes only the expansion
  // of ~ and the SSH folder, not the search of the Git configuration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
  git_libgit2_opts(GIT_OPT_SET_HOMEDIR,
                   QFile::encodeName(m_context.dataFolder).constData());
}

SyncService::~SyncService() {
  for (const std::shared_ptr<std::atomic_bool> &stop :
       std::as_const(m_clones)) {
    stop->store(true);
  }
  for (const std::shared_ptr<Slot> &slot : std::as_const(m_slots)) {
    slot->cancel->store(true);
    slot->saveTimer->stop();
    slot->scheduleTimer->stop();
  }
  m_pool.waitForDone();
}

void SyncService::setRepositories(const QList<Repository> &repositories) {
  const bool appStart = !m_started;
  m_started = true;
  for (const Repository &repository : repositories) {
    std::shared_ptr<Slot> slot = m_slots.value(repository.id);
    const bool added = !slot;
    if (added) {
      slot = std::make_shared<Slot>();
      slot->saveTimer = m_context.timers();
      slot->scheduleTimer = m_context.timers();
      m_slots.insert(repository.id, slot);
    }
    const SyncSettings before = slot->repository.sync;
    slot->repository = repository;
    slot->removed = false;
    const SyncSettings &after = repository.sync;
    if (added || before.remoteUrl != after.remoteUrl ||
        before.triggers.schedule != after.triggers.schedule ||
        before.intervalMinutes != after.intervalMinutes) {
      arm(*slot);
    }
    if (appStart) {
      request(repository.id, SyncTrigger::AppStart);
    }
  }
  const QList<QUuid> known = m_slots.keys();
  for (const QUuid id : known) {
    if (std::ranges::contains(repositories, id, &Repository::id)) {
      continue;
    }
    Slot &slot = *m_slots.value(id);
    slot.saveTimer->stop();
    slot.scheduleTimer->stop();
    if (slot.busy) {
      slot.cancel->store(true);
      slot.removed = true;
    } else {
      m_slots.remove(id);
    }
  }
}

void SyncService::request(QUuid repository, SyncTrigger trigger) {
  const std::shared_ptr<Slot> slot = m_slots.value(repository);
  if (!slot || !allows(*slot, trigger)) {
    return;
  }
  if (trigger == SyncTrigger::Save) {
    slot->saveTimer->start(saveDelay, [this, repository] {
      enqueue(repository, SyncTrigger::Save);
    });
    return;
  }
  enqueue(repository, trigger);
}

void SyncService::enqueue(QUuid repository, SyncTrigger trigger) {
  const std::shared_ptr<Slot> slot = m_slots.value(repository);
  if (!slot || !allows(*slot, trigger)) {
    return;
  }
  if (slot->busy) {
    if (!slot->again || trigger == SyncTrigger::Button) {
      slot->again = trigger;
    }
    return;
  }
  start(repository);
}

SyncState SyncService::state(QUuid repository) const {
  const std::shared_ptr<Slot> slot = m_slots.value(repository);
  return slot ? slot->state : SyncState::Idle;
}

GitGuard SyncService::guard(QUuid repository) const {
  const std::shared_ptr<Slot> slot = m_slots.value(repository);
  return slot ? slot->guard : GitGuard{};
}

QString SyncService::error(QUuid repository) const {
  const std::shared_ptr<Slot> slot = m_slots.value(repository);
  return slot ? slot->error : QString();
}

QStringList SyncService::logLines(QUuid repository) const {
  const QDir data(m_context.dataFolder);
  QStringList entries =
      entriesOf(linesOf(data.filePath(AppPaths::oldLog(repository))) +
                linesOf(data.filePath(AppPaths::log(repository))));
  std::ranges::reverse(entries);
  return entries;
}

bool SyncService::allows(const Slot &slot, SyncTrigger trigger) {
  const SyncSettings &sync = slot.repository.sync;
  if (sync.remoteUrl.isEmpty() || slot.removed) {
    return false;
  }
  if (trigger == SyncTrigger::Button) {
    return true;
  }
  if (slot.state == SyncState::Blocked) {
    return false;
  }
  switch (trigger) {
  case SyncTrigger::AppStart:
    return sync.triggers.appStart;
  case SyncTrigger::Refresh:
    return sync.triggers.refresh;
  case SyncTrigger::Save:
    return sync.triggers.save;
  case SyncTrigger::Schedule:
    return sync.triggers.schedule;
  case SyncTrigger::Button:
    break;
  }
  return true;
}

void SyncService::arm(Slot &slot) {
  const SyncSettings &sync = slot.repository.sync;
  if (sync.remoteUrl.isEmpty() || !sync.triggers.schedule) {
    slot.scheduleTimer->stop();
    return;
  }
  const QUuid id = slot.repository.id;
  slot.scheduleTimer->start(std::chrono::minutes(sync.intervalMinutes),
                            [this, id] {
                              request(id, SyncTrigger::Schedule);
                              if (const auto found = m_slots.value(id)) {
                                arm(*found);
                              }
                            });
}

void SyncService::start(QUuid repository) {
  const std::shared_ptr<Slot> slot = m_slots.value(repository);
  slot->busy = true;
  setState(*slot, SyncState::Queued);
  m_context.host->beforeSync(repository).then(this, [this, repository] {
    const std::shared_ptr<Slot> current = m_slots.value(repository);
    if (!current || current->removed) {
      finish(repository, std::unexpected(GitSyncError{
                             .message = tr("The repository is gone"),
                             .committed = {},
                             .merged = {},
                             .received = {}}));
      return;
    }
    loginOf(*current).then(
        this,
        [this, repository](const std::expected<GitLogin, QString> &login) {
          if (!login) {
            finish(repository,
                   std::unexpected(GitSyncError{.message = login.error(),
                                                .committed = {},
                                                .merged = {},
                                                .received = {}}));
            return;
          }
          run(repository, *login);
        });
  });
}

void SyncService::run(QUuid repository, const GitLogin &login) {
  const std::shared_ptr<Slot> slot = m_slots.value(repository);
  setState(*slot, SyncState::Running);
  const SyncSettings &sync = slot->repository.sync;
  const QDir data(m_context.dataFolder);
  const SyncJob job{
      .folder = data.filePath(AppPaths::repository(repository)),
      .log = data.filePath(AppPaths::log(repository)),
      .oldLog = data.filePath(AppPaths::oldLog(repository)),
      .options = {.branch = sync.branch,
                  .message = sync.commitMessage,
                  .committer = {.name = sync.committerName,
                                .email = sync.committerEmail},
                  .now = m_context.clock(),
                  .formats = m_context.formats},
      .login = login,
      .cancel = slot->cancel,
      .progress =
          [progress = m_context.progress, repository](const GitProgress &step) {
            if (progress) {
              progress(repository, step);
            }
          },
      .hostKey = hostKeyCheck(slot->cancel),
  };
  QtConcurrent::run(&m_pool, [job] { return ::run(job); })
      .then(this,
            [this, repository](
                const std::expected<GitSyncResult, GitSyncError> &result) {
              finish(repository, result);
            });
}

void SyncService::finish(
    QUuid repository,
    const std::expected<GitSyncResult, GitSyncError> &result) {
  const std::shared_ptr<Slot> slot = m_slots.value(repository);
  if (!slot) {
    return;
  }
  slot->busy = false;
  if (slot->removed) {
    m_slots.remove(repository);
    return;
  }
  // A failed sync can have changed the folder before its failure.
  const QList<GitFileChange> &received =
      result ? result->received : result.error().received;
  QStringList changed;
  changed.reserve(received.size());
  for (const GitFileChange &change : received) {
    changed.append(change.path);
  }
  if (!changed.isEmpty()) {
    m_context.host->afterSync(repository, changed);
  }
  if (!result) {
    slot->error = result.error().message;
    setState(*slot, SyncState::Failed);
  } else if (result->blocked) {
    slot->guard = result->guard;
    setState(*slot, SyncState::Blocked);
  } else {
    setState(*slot, SyncState::Idle);
  }
  if (const std::optional<SyncTrigger> again = std::exchange(slot->again, {})) {
    enqueue(repository, *again);
  }
}

QFuture<std::expected<void, QString>>
SyncService::connectRemote(QUuid repository, const GitRemote &remote) {
  return QtConcurrent::run(&m_pool, [folder = folderOf(repository), remote] {
    return GitRepository::init(folder, remote)
        .transform([](const GitRepository &) {});
  });
}

QFuture<std::expected<void, QString>>
SyncService::clone(QUuid repository, const GitRemote &remote,
                   const GitLogin &login) {
  auto stop = std::make_shared<std::atomic_bool>(false);
  m_clones.insert(repository, stop);
  return QtConcurrent::run(
             &m_pool,
             [folder = folderOf(repository), remote, login, stop,
              progress = m_context.progress, repository,
              hostKey = hostKeyCheck(stop)] {
               const GitTransfer transfer{
                   .progress =
                       [&progress, repository](const GitProgress &step) {
                         if (progress) {
                           progress(repository, step);
                         }
                       },
                   .cancel = stop.get(),
                   .login = login,
                   .hostKey = hostKey};
               return GitRepository::clone(remote, folder, transfer)
                   .transform([](const GitRepository &) {});
             })
      .then(this, [this, repository](std::expected<void, QString> done) {
        m_clones.remove(repository);
        return done;
      });
}

void SyncService::cancelClone(QUuid repository) {
  if (const auto stop = m_clones.value(repository)) {
    stop->store(true);
  }
}

QFuture<std::expected<GitResetPlan, QString>>
SyncService::resetPlan(QUuid repository) {
  const auto slot = take(repository);
  if (!slot) {
    return QtFuture::makeReadyValueFuture(
        std::expected<GitResetPlan, QString>(std::unexpected(slot.error())));
  }
  return loginOf(**slot)
      .then(this,
            [this, folder = folderOf(repository),
             branch = (*slot)->repository.sync.branch,
             cancel = (*slot)->cancel](
                const std::expected<GitLogin, QString> &login) {
              return QtConcurrent::run(
                  &m_pool,
                  [folder, branch, cancel, login,
                   hostKey = hostKeyCheck(
                       cancel)]() -> std::expected<GitResetPlan, QString> {
                    if (!login) {
                      return std::unexpected(login.error());
                    }
                    auto git = GitRepository::open(folder);
                    if (!git) {
                      return std::unexpected(git.error());
                    }
                    return git->resetPlan(branch, {.progress = {},
                                                   .cancel = cancel.get(),
                                                   .login = *login,
                                                   .hostKey = hostKey});
                  });
            })
      .unwrap()
      .then(this,
            [this, repository](std::expected<GitResetPlan, QString> plan) {
              release(repository);
              return plan;
            });
}

QFuture<std::expected<void, QString>>
SyncService::reset(QUuid repository, const GitResetPlan &plan) {
  const auto slot = take(repository);
  if (!slot) {
    return QtFuture::makeReadyValueFuture(
        std::expected<void, QString>(std::unexpected(slot.error())));
  }
  const QDir data(m_context.dataFolder);
  return QtConcurrent::run(
             &m_pool,
             [folder = folderOf(repository), plan,
              log = data.filePath(AppPaths::log(repository)),
              oldLog = data.filePath(AppPaths::oldLog(repository)),
              now = m_context.clock()]() -> std::expected<void, QString> {
               auto git = GitRepository::open(folder);
               if (!git) {
                 return std::unexpected(git.error());
               }
               auto done = git->reset(plan);
               if (done) {
                 appendLog(log, oldLog, resetLines(now, plan.paths));
               }
               return done;
             })
      .then(this, [this, repository,
                   paths = plan.paths](std::expected<void, QString> done) {
        if (done && !paths.isEmpty()) {
          m_context.host->afterSync(repository, paths);
        }
        if (done) {
          if (const auto found = m_slots.value(repository)) {
            // A reset ends the stop of the guard.
            setState(*found, SyncState::Idle);
          }
        }
        release(repository);
        return done;
      });
}

QFuture<std::expected<GitLogin, QString>>
SyncService::loginOf(const Slot &slot) {
  const SyncSettings &sync = slot.repository.sync;
  if (sync.credential == CredentialKind::GitHub) {
    return gitHubLogin(*m_context.secrets, sync.userName);
  }
  if (sync.credential == CredentialKind::Ssh) {
    return sshLogin(*m_context.secrets, sync.sshKey);
  }
  if (sync.credential != CredentialKind::Password) {
    return QtFuture::makeReadyValueFuture(
        std::expected<GitLogin, QString>(GitLogin{}));
  }
  return m_context.secrets->read(passwordKey(slot.repository.id))
      .then(this,
            [userName =
                 sync.userName](const std::expected<QString, QString> &secret)
                -> std::expected<GitLogin, QString> {
              if (!secret) {
                return std::unexpected(secret.error());
              }
              return GitLogin{.userName = userName, .password = *secret};
            });
}

QFuture<bool> SyncService::askHostKey(const HostKey &key) {
  return ask(key, ++m_lastWaiter);
}

QFuture<bool> SyncService::ask(const HostKey &key, quint64 waiter) {
  auto answer = std::make_shared<QPromise<bool>>();
  answer->start();
  QFuture<bool> future = answer->future();
  const auto joined = std::ranges::find(m_questions, key, &Question::key);
  if (joined != m_questions.end()) {
    joined->answers.append({waiter, answer});
    return future;
  }
  m_questions.append({.key = key, .answers = {{waiter, answer}}});
  if (m_questions.size() == 1) {
    Q_EMIT hostKeyAsked();
  }
  return future;
}

void SyncService::withdraw(quint64 waiter) {
  const auto waits = [waiter](const Question &question) {
    return std::ranges::contains(
        question.answers, waiter,
        &decltype(question.answers)::value_type::first);
  };
  const auto found = std::ranges::find_if(std::as_const(m_questions), waits);
  if (found == m_questions.cend()) {
    return;
  }
  const qsizetype index = found - m_questions.cbegin();
  Question question = m_questions.takeAt(index);
  // The promise goes, and its future is cancelled.
  question.answers.removeIf(
      [waiter](const auto &answer) { return answer.first == waiter; });
  if (!question.answers.isEmpty()) {
    m_questions.insert(index, std::move(question));
  } else if (index == 0) {
    Q_EMIT hostKeyAsked();
  }
}

std::optional<HostKey> SyncService::hostKeyQuestion() const {
  if (m_questions.isEmpty()) {
    return std::nullopt;
  }
  return m_questions.constFirst().key;
}

void SyncService::answerHostKey(bool trust) {
  if (m_questions.isEmpty()) {
    return;
  }
  const Question question = m_questions.takeFirst();
  for (const auto &[waiter, answer] : question.answers) {
    answer->addResult(trust);
    answer->finish();
  }
  Q_EMIT hostKeyAsked();
}

std::function<std::expected<void, QString>(const HostKey &)>
SyncService::hostKeyCheck(std::shared_ptr<std::atomic_bool> cancel) {
  return [this, paths = AppPaths(m_context.dataFolder),
          stop = std::move(cancel)](const HostKey &key) {
    return KnownHosts(paths).check(key, [this, &stop](const HostKey &asked) {
      return waitForTrust(asked, *stop);
    });
  };
}

bool SyncService::waitForTrust(const HostKey &key,
                               const std::atomic_bool &cancel) {
  struct Answer {
    QSemaphore ready;
    std::atomic_bool trusted = false;
    // Only the thread of the service uses it.
    quint64 waiter = 0;
  };
  auto answer = std::make_shared<Answer>();
  QMetaObject::invokeMethod(
      this,
      [this, key, answer] {
        answer->waiter = ++m_lastWaiter;
        ask(key, answer->waiter)
            .then([answer](bool trusted) {
              answer->trusted.store(trusted);
              answer->ready.release();
            })
            .onCanceled([answer] { answer->ready.release(); });
      },
      Qt::QueuedConnection);
  while (!answer->ready.tryAcquire(1, answerPoll)) {
    if (cancel.load()) {
      // After the question, which the same queue carries.
      QMetaObject::invokeMethod(
          this, [this, answer] { withdraw(answer->waiter); },
          Qt::QueuedConnection);
      return false;
    }
  }
  return answer->trusted.load();
}

std::expected<std::shared_ptr<SyncService::Slot>, QString>
SyncService::take(QUuid repository) {
  std::shared_ptr<Slot> slot = m_slots.value(repository);
  if (!slot || slot->repository.sync.remoteUrl.isEmpty()) {
    return std::unexpected(tr("The repository has no remote"));
  }
  if (slot->busy) {
    return std::unexpected(tr("A sync of the repository runs"));
  }
  slot->busy = true;
  return slot;
}

void SyncService::release(QUuid repository) {
  const std::shared_ptr<Slot> slot = m_slots.value(repository);
  if (!slot) {
    return;
  }
  slot->busy = false;
  if (slot->removed) {
    m_slots.remove(repository);
    return;
  }
  if (const std::optional<SyncTrigger> again = std::exchange(slot->again, {})) {
    enqueue(repository, *again);
  }
}

QString SyncService::folderOf(QUuid repository) const {
  return QDir(m_context.dataFolder).filePath(AppPaths::repository(repository));
}

void SyncService::setState(Slot &slot, SyncState state) {
  if (slot.state == state) {
    return;
  }
  slot.state = state;
  Q_EMIT stateChanged(slot.repository.id);
}
