#pragma once

#include "clock.h"
#include "gitrepository.h"
#include "knownhosts.h"
#include "repository.h"
#include "secretstore.h"
#include "timer.h"

#include <QDateTime>
#include <QFuture>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPromise>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QUuid>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

// What the app does around a sync.
class SyncHost {
public:
  SyncHost() = default;
  virtual ~SyncHost() = default;
  Q_DISABLE_COPY_MOVE(SyncHost)

  // Before the commit of a sync of `repository`: the editors save their text.
  // The future ends after the saves.
  virtual QFuture<void> beforeSync(QUuid repository) = 0;
  // After a sync: `changed` holds the paths that the sync changed in the
  // folder of `repository`.
  virtual void afterSync(QUuid repository, const QStringList &changed) = 0;
};

// SYNC-03 and SYNC-04: what asks for a sync.
enum class SyncTrigger {
  // The button of the user. It also syncs a blocked repository.
  Button,
  AppStart,
  Refresh,
  // It waits for saveDelay after the last save.
  Save,
  Schedule,
};

enum class SyncState {
  Idle,
  // A sync waits for the saves of the editors, the secret or a thread.
  Queued,
  Running,
  // GIT-09: the guard stopped the last sync. Only the button syncs again.
  Blocked,
  Failed,
};

struct SyncContext {
  QString dataFolder;
  SyncHost *host = nullptr;
  SecretStore *secrets = nullptr;
  Clock clock;
  TimerFactory timers;
  // Each report of progress of a sync, on the thread of the sync.
  std::function<void(QUuid, const GitProgress &)> progress;
  // GitSyncOptions::formats of each sync.
  const FormatRegistry *formats = nullptr;
};

// Runs the Git syncs of the repositories, one at a time for each repository,
// on threads of its own. Writes the log of each sync.
class SyncService : public QObject {
  Q_OBJECT

public:
  static constexpr std::chrono::seconds saveDelay{30};
  // The size at which the log starts a new file.
  static constexpr qint64 maxLogSize = qint64{1024} * 1024;

  explicit SyncService(SyncContext context, QObject *parent = nullptr);
  // Cancels each sync and waits for it.
  ~SyncService() override;
  Q_DISABLE_COPY_MOVE(SyncService)

  // The repositories and their settings. A repository with no remote URL
  // never syncs (NFR-01). The first list is the start of the app.
  void setRepositories(const QList<Repository> &repositories);
  // One sync runs for a repository at a time. A request during a run queues
  // one more run, and more requests change nothing. A trigger that the
  // settings turn off does nothing.
  void request(QUuid repository, SyncTrigger trigger);

  [[nodiscard]] SyncState state(QUuid repository) const;
  // The counts of the guard at the last blocked sync.
  [[nodiscard]] GitGuard guard(QUuid repository) const;
  // The error of the last failed sync.
  [[nodiscard]] QString error(QUuid repository) const;
  // SYNC-10: the entries of the log, newest first. The entry of a failure
  // holds each line of its message.
  [[nodiscard]] QStringList logLines(QUuid repository) const;

  // GIT-02: makes the folder of `repository` a Git repository with the files
  // in it, and `remote` as its origin.
  QFuture<std::expected<void, QString>> connectRemote(QUuid repository,
                                                      const GitRemote &remote);
  // REPO-01: clones `remote` into the missing or empty folder of
  // `repository`. A failure, a cancel or the destructor removes the folder.
  QFuture<std::expected<void, QString>>
  clone(QUuid repository, const GitRemote &remote, const GitLogin &login);
  void cancelClone(QUuid repository);
  // Q-26: fetches, and lists what reset() changes. Fails while a sync runs.
  QFuture<std::expected<GitResetPlan, QString>> resetPlan(QUuid repository);
  // Q-26: gives the changed paths to the host. Fails while a sync runs.
  QFuture<std::expected<void, QString>> reset(QUuid repository,
                                              const GitResetPlan &plan);

  // D20: asks the user about the key of an unknown host, after the questions
  // before it. A question about the same key joins it, so one answer settles
  // both. True trusts the key.
  QFuture<bool> askHostKey(const HostKey &key);
  // The key of the oldest question, or none.
  [[nodiscard]] std::optional<HostKey> hostKeyQuestion() const;
  // Answers the oldest question.
  void answerHostKey(bool trust);

Q_SIGNALS:
  void stateChanged(QUuid repository);
  // hostKeyQuestion() changed: a new question, or none.
  void hostKeyAsked();

private:
  struct Slot;

  [[nodiscard]] static bool allows(const Slot &slot, SyncTrigger trigger);
  // Starts a sync, or queues one after the running one.
  void enqueue(QUuid repository, SyncTrigger trigger);
  void arm(Slot &slot);
  void start(QUuid repository);
  void run(QUuid repository, const GitLogin &login);
  // The check of the host keys of the transfers of a sync or a clone. On the
  // thread of the transfer, it waits for the answer of the user, or for
  // `cancel`.
  std::function<std::expected<void, QString>(const HostKey &)>
  hostKeyCheck(std::shared_ptr<std::atomic_bool> cancel);
  bool waitForTrust(const HostKey &key, const std::atomic_bool &cancel);
  // Asks about `key` for the waiter `waiter`.
  QFuture<bool> ask(const HostKey &key, quint64 waiter);
  // The waiter `waiter` no longer waits. A question with no waiter goes.
  void withdraw(quint64 waiter);
  void finish(QUuid repository,
              const std::expected<GitSyncResult, GitSyncError> &result);
  void setState(Slot &slot, SyncState state);
  // The secret of the remote of `slot`, from the store.
  QFuture<std::expected<GitLogin, QString>> loginOf(const Slot &slot);
  // Takes the repository for work other than a sync, or fails while a sync
  // runs.
  std::expected<std::shared_ptr<Slot>, QString> take(QUuid repository);
  // Gives back the repository that take() took.
  void release(QUuid repository);
  [[nodiscard]] QString folderOf(QUuid repository) const;

  SyncContext m_context;
  QHash<QUuid, std::shared_ptr<Slot>> m_slots;
  // False until the first list of repositories.
  bool m_started = false;
  // The cancel flags of the clones that run.
  QHash<QUuid, std::shared_ptr<std::atomic_bool>> m_clones;
  // D20: a question about a host key, and the answers that its waiters get.
  struct Question {
    HostKey key;
    QList<std::pair<quint64, std::shared_ptr<QPromise<bool>>>> answers;
  };
  // Oldest first.
  QList<Question> m_questions;
  quint64 m_lastWaiter = 0;
  QThreadPool m_pool;
};
