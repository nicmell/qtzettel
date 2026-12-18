#pragma once

#include "gitcredentials.h"
#include "knownhosts.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>

#include <atomic>
#include <expected>
#include <functional>
#include <memory>

class FormatRegistry;
struct git_repository;

// A remote and its branch.
struct GitRemote {
  QString url;
  // GIT-04: empty for the default branch of the remote.
  QString branch;
};

struct GitIdentity {
  QString name;
  QString email;
};

// What a sync commits, and where it sends the commit.
struct GitSyncOptions {
  // GIT-04: the branch of the remote. Empty: the default branch of the
  // remote, or else the local branch.
  QString branch;
  // GIT-05: the commit message, with the variables of replaceVariables().
  QString message;
  // The author and the committer. An empty name commits as QtZettel, and an
  // empty email as qtzettel@localhost, because libgit2 refuses both.
  GitIdentity committer;
  // The time of the commit, of the date patterns of the message and of the
  // names of the conflict copies.
  QDateTime now;
  // The formats that merge the files that both sides changed. None: each file
  // merges by lines.
  const FormatRegistry *formats = nullptr;
};

enum class GitStage {
  Fetch,
  Push,
};

struct GitProgress {
  GitStage stage = GitStage::Fetch;
  qsizetype done = 0;
  qsizetype total = 0;
};

// The callbacks of a call that talks to a remote. Each one runs on the thread
// of the call.
struct GitTransfer {
  std::function<void(const GitProgress &)> progress;
  // The call stops with an error soon after it turns true.
  const std::atomic_bool *cancel = nullptr;
  GitLogin login;
  // D20: the answer to the host key of an SSH remote. Empty: each SSH host is
  // refused.
  std::function<std::expected<void, QString>(const HostKey &)> hostKey =
      nullptr;
};

enum class GitChangeKind {
  Added,
  Modified,
  Deleted,
};

struct GitFileChange {
  QString path;
  GitChangeKind kind = GitChangeKind::Modified;

  friend bool operator==(const GitFileChange &,
                         const GitFileChange &) = default;
};

// GIT-09: the tracked files at the start of a sync, and how many of them the
// folder lacks.
struct GitGuard {
  qsizetype tracked = 0;
  qsizetype missing = 0;
};

struct GitSyncResult {
  // GIT-09: the guard stopped the sync before its commit.
  bool blocked = false;
  GitGuard guard;
  // The files of the commit of the local changes.
  QList<GitFileChange> committed;
  // The files that a format merged, by their path after the merge.
  QStringList merged;
  // The files that the changes of the remote changed in the folder.
  QList<GitFileChange> received;
};

// A sync that failed, with what it did before the failure.
struct GitSyncError {
  QString message;
  // The files of the commit of the local changes, which stays.
  QList<GitFileChange> committed;
  // The files that a format merged, by their path after the merge.
  QStringList merged;
  // The files that the changes of the remote changed in the folder.
  QList<GitFileChange> received;
};

// Q-26: what a reset to the remote branch changes.
struct GitResetPlan {
  // The commit of the remote branch at the fetch of the plan.
  QString commit;
  // The tracked files that the reset changes or removes.
  QStringList paths;
};

// One Git repository with its files, through libgit2. One thread at a time
// uses it.
class GitRepository {
  Q_DECLARE_TR_FUNCTIONS(GitRepository)

public:
  // Makes a repository of the files of `folder`, with `remote` as origin. The
  // branch of `remote` names the first local branch. Empty: the default of
  // libgit2. A folder with a repository keeps it, and gets the new URL. A URL
  // that RemoteUrl refuses makes no repository.
  static std::expected<GitRepository, QString> init(const QString &folder,
                                                    const GitRemote &remote);
  // REPO-01: `folder` must be empty or missing. A failure or a cancel
  // removes it. A URL that RemoteUrl refuses makes no folder.
  static std::expected<GitRepository, QString>
  clone(const GitRemote &remote, const QString &folder,
        const GitTransfer &transfer);
  static std::expected<GitRepository, QString> open(const QString &folder);

  GitRepository(GitRepository &&) noexcept;
  GitRepository &operator=(GitRepository &&) noexcept;
  ~GitRepository();

  // The local branch, which can have no commit yet.
  [[nodiscard]] std::expected<QString, QString> branch() const;
  // GIT-07 to GIT-09: commits the local changes, merges the remote branch and
  // pushes. A remote branch that moves before the push makes the sync fetch
  // and merge again.
  std::expected<GitSyncResult, GitSyncError> sync(const GitSyncOptions &options,
                                                  const GitTransfer &transfer);
  // Fetches the remote branch, and lists what reset() changes. An empty
  // `branch` is the one of GitSyncOptions::branch.
  std::expected<GitResetPlan, QString> resetPlan(const QString &branch,
                                                 const GitTransfer &transfer);
  // Q-26: moves the local branch, the index and the tracked files to the
  // commit of `plan`. Untracked files stay.
  std::expected<void, QString> reset(const GitResetPlan &plan);

private:
  struct Free {
    void operator()(git_repository *repository) const;
  };

  GitRepository(git_repository *repository, QString folder);

  std::unique_ptr<git_repository, Free> m_repository;
  QString m_folder;
};
