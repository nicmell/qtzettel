#include "gitrepository.h"

#include "documentformat.h"
#include "filenames.h"
#include "formatregistry.h"
#include "remoteurl.h"
#include "textvariables.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QStringList>
#include <QStringTokenizer>
#include <QStringView>
#include <QUrl>

#include <git2/blob.h>
#include <git2/branch.h>
#include <git2/buffer.h>
#include <git2/cert.h>
#include <git2/checkout.h>
#include <git2/clone.h>
#include <git2/commit.h>
#include <git2/config.h>
#include <git2/diff.h>
#include <git2/errors.h>
#include <git2/graph.h>
#include <git2/index.h>
#include <git2/indexer.h>
#include <git2/merge.h>
#include <git2/object.h>
#include <git2/oid.h>
#include <git2/refs.h>
#include <git2/remote.h>
#include <git2/repository.h>
#include <git2/reset.h>
#include <git2/signature.h>
#include <git2/strarray.h>
#include <git2/sys/errors.h>
#include <git2/tree.h>

#include <QHash>
#include <QSet>

#include <algorithm>
#include <array>
#include <optional>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr const char *remoteName = "origin";
// The names of the temporary files of safeWrite().
constexpr QByteArrayView temporaryFiles = ".*.????????.tmp";
// GIT-07: a push that the remote refuses because the branch moved goes back
// to the fetch this many times.
constexpr int maxPushRetries = 3;
// The most text of the server, from its end, that the error of a refused
// push shows.
constexpr qsizetype maxServerText = 4096;
// The status of a push that a hook of the server refused. GitHub refuses a
// file over 100 MiB with it.
constexpr QStringView declinedByHook = u"pre-receive hook declined";
// GIT-09
constexpr qsizetype guardMinimum = 10;
constexpr int secondsPerMinute = 60;

template <typename T, void (*Release)(T *)> struct Releaser {
  void operator()(T *handle) const { Release(handle); }
};
template <typename T, void (*Release)(T *)>
using Owned = std::unique_ptr<T, Releaser<T, Release>>;

using OwnedRepository = Owned<git_repository, git_repository_free>;
using OwnedCommit = Owned<git_commit, git_commit_free>;
using OwnedTree = Owned<git_tree, git_tree_free>;
using OwnedIndex = Owned<git_index, git_index_free>;
using OwnedRemote = Owned<git_remote, git_remote_free>;
using OwnedReference = Owned<git_reference, git_reference_free>;
using OwnedSignature = Owned<git_signature, git_signature_free>;
using OwnedDiff = Owned<git_diff, git_diff_free>;
using OwnedObject = Owned<git_object, git_object_free>;
using OwnedConfig = Owned<git_config, git_config_free>;
using OwnedBlob = Owned<git_blob, git_blob_free>;

// The options of libgit2 that `init` fills, as the *_INIT macros do.
template <typename Options>
Options gitOptions(int (*init)(Options *, unsigned int), unsigned int version) {
  // NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization)
  Options options{};
  init(&options, version);
  return options;
}

QString gitMessage() { return QString::fromUtf8(git_error_last()->message); }

std::unexpected<QString> failure() { return std::unexpected(gitMessage()); }

QByteArray branchReference(const QString &branch) {
  return "refs/heads/" + branch.toUtf8();
}

QByteArray trackingReference(const QString &branch) {
  return "refs/remotes/" + QByteArray(remoteName) + '/' + branch.toUtf8();
}

QString withoutPrefix(const char *reference) {
  constexpr QByteArrayView heads = "refs/heads/";
  QByteArrayView name(reference);
  if (name.startsWith(heads)) {
    name = name.sliced(heads.size());
  }
  return QString::fromUtf8(name);
}

bool isCancelled(const GitTransfer &transfer) {
  return transfer.cancel != nullptr && transfer.cancel->load();
}

QString cancelled() { return GitRepository::tr("Cancelled"); }

void report(const GitTransfer &transfer, const GitProgress &progress) {
  if (transfer.progress) {
    transfer.progress(progress);
  }
}

// The payload of the callbacks of one connection to the remote.
struct Connection {
  const GitTransfer *transfer;
  GitCredentials credentials;
  // The status of a reference that the remote refused in a push.
  QString refusal;
  // The end of the text that the server sent beside the data.
  QByteArray serverText;
  // D20: the host of an SSH remote as the known hosts name it.
  QString knownHost;
  // Why the check of the host key refused the remote. libgit2 replaces the
  // error of the check with one of its own.
  QString hostKeyError;
  // The scheme, the host and the port of an HTTP or HTTPS remote, the only
  // ones that get the credentials. libgit2 follows the redirect of the first
  // request to any host. Empty for another remote.
  QString webOrigin;
};

// The default port of the scheme HTTP or HTTPS, else -1.
int defaultWebPort(const QString &scheme) {
  constexpr int httpsPort = 443;
  constexpr int httpPort = 80;
  if (scheme == u"https"_s) {
    return httpsPort;
  }
  return scheme == u"http"_s ? httpPort : -1;
}

// The scheme, the host and the port of `url` in the form of git_net_url_fmt()
// of libgit2: an IPv6 address with no brackets, and no default port. Empty for
// a scheme other than HTTP and HTTPS.
QString webOriginOf(const QUrl &url) {
  const QString scheme = url.scheme().toLower();
  const int defaultPort = defaultWebPort(scheme);
  if (defaultPort < 0 || url.host().isEmpty()) {
    return {};
  }
  QString origin = scheme + u"://"_s + url.host().toLower();
  if (const int port = url.port(defaultPort); port != defaultPort) {
    origin += u':' + QString::number(port);
  }
  return origin;
}

// The scheme, the host and the port of the URL that libgit2 gives the
// callback of the credentials. QUrl does not read it: an IPv6 address has no
// brackets there.
QString callbackOriginOf(const char *url) {
  const QString text = QString::fromUtf8(url);
  const qsizetype schemeEnd = text.indexOf(u"://"_s);
  if (schemeEnd < 0) {
    return {};
  }
  const qsizetype start = schemeEnd + 3;
  const qsizetype pathStart = text.indexOf(u'/', start);
  QStringView authority = QStringView(text).sliced(
      start, (pathStart < 0 ? text.size() : pathStart) - start);
  if (const qsizetype userEnd = authority.lastIndexOf(u'@'); userEnd >= 0) {
    authority = authority.sliced(userEnd + 1);
  }
  return (text.first(start) + authority).toLower();
}

Connection connectionFor(const GitTransfer &transfer, const char *url) {
  const auto remote = RemoteUrl::parse(QString::fromUtf8(url));
  return {.transfer = &transfer,
          .credentials = GitCredentials(transfer.login),
          .refusal = {},
          .serverText = {},
          .knownHost = remote ? remote->knownHost() : QString(),
          .hostKeyError = {},
          .webOrigin = webOriginOf(QUrl(QString::fromUtf8(url)))};
}

QString failureOf(const Connection &connection) {
  if (isCancelled(*connection.transfer)) {
    return cancelled();
  }
  return connection.hostKeyError.isEmpty() ? gitMessage()
                                           : connection.hostKeyError;
}

std::expected<void, QString> checkHostKey(const Connection &connection,
                                          const git_cert_hostkey &cert) {
  if ((cert.type & GIT_CERT_SSH_RAW) == 0 || !connection.transfer->hostKey) {
    return std::unexpected(
        GitRepository::tr("The app cannot check the host key of %1")
            .arg(connection.knownHost));
  }
  return connection.transfer->hostKey(hostKeyOf(
      connection.knownHost,
      QByteArray(cert.hostkey, static_cast<qsizetype>(cert.hostkey_len))));
}

// The parameters are the ones of git_transport_certificate_check_cb. D20: the
// answer to an SSH host key comes from the known hosts of the app, and not
// from the `valid` of libgit2, which reads the known hosts of the user.
int onCertificate(git_cert *cert, int, const char *, void *payload) {
  if (cert->cert_type != GIT_CERT_HOSTKEY_LIBSSH2) {
    return GIT_PASSTHROUGH;
  }
  auto &connection = *static_cast<Connection *>(payload);
  // libgit2 gives a git_cert_hostkey, which starts with its git_cert.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto &hostKey = *reinterpret_cast<const git_cert_hostkey *>(cert);
  const auto checked = checkHostKey(connection, hostKey);
  if (!checked) {
    connection.hostKeyError = checked.error();
    return GIT_ECERTIFICATE;
  }
  return 0;
}

// The parameters are the ones of git_credential_acquire_cb.
// NOLINTNEXTLINE(readability-function-size,bugprone-easily-swappable-parameters)
int onCredential(git_credential **out, const char *url, const char *userName,
                 unsigned int allowedTypes, void *payload) {
  auto &connection = *static_cast<Connection *>(payload);
  if (!connection.webOrigin.isEmpty() &&
      callbackOriginOf(url) != connection.webOrigin) {
    return GIT_PASSTHROUGH;
  }
  return connection.credentials.answer(out, userName, allowedTypes);
}

int onFetchProgress(const git_indexer_progress *stats, void *payload) {
  const auto &connection = *static_cast<Connection *>(payload);
  report(*connection.transfer, {.stage = GitStage::Fetch,
                                .done = stats->received_objects,
                                .total = stats->total_objects});
  return isCancelled(*connection.transfer) ? -1 : 0;
}

int onPushProgress(unsigned int current, unsigned int total, size_t,
                   void *payload) {
  const auto &connection = *static_cast<Connection *>(payload);
  report(*connection.transfer,
         {.stage = GitStage::Push, .done = current, .total = total});
  return isCancelled(*connection.transfer) ? -1 : 0;
}

int onSideband(const char *text, int length, void *payload) {
  auto *connection = static_cast<Connection *>(payload);
  QByteArray &kept = connection->serverText;
  kept.append(text, std::max(length, 0));
  if (kept.size() > maxServerText) {
    // The line that the cut splits goes too.
    qsizetype from = kept.size() - maxServerText;
    while (from < kept.size() && kept.at(from - 1) != '\n' &&
           kept.at(from - 1) != '\r') {
      ++from;
    }
    kept.remove(0, from);
  }
  return isCancelled(*connection->transfer) ? -1 : 0;
}

// The status of a refused push with the lines of the text of the server. A
// carriage return ends each state of a line of progress, and some servers end
// each line with one before its line feed.
QString refusalOf(const Connection &connection) {
  const QString text = QString::fromUtf8(connection.serverText);
  QStringList lines{connection.refusal};
  lines.reserve(text.count(u'\n') + 2);
  for (const QStringView line : qTokenize(text, u'\n')) {
    const QStringView ended = line.trimmed();
    const QStringView shown =
        ended.sliced(ended.lastIndexOf(u'\r') + 1).trimmed();
    if (!shown.isEmpty()) {
      lines.append(shown.toString());
    }
  }
  return lines.join(u'\n');
}

int onPushUpdate(const char *, const char *status, void *payload) {
  if (status != nullptr) {
    static_cast<Connection *>(payload)->refusal = QString::fromUtf8(status);
  }
  return 0;
}

git_remote_callbacks callbacksFor(Connection &connection) {
  auto callbacks =
      gitOptions(git_remote_init_callbacks, GIT_REMOTE_CALLBACKS_VERSION);
  callbacks.credentials = onCredential;
  callbacks.certificate_check = onCertificate;
  callbacks.sideband_progress = onSideband;
  callbacks.transfer_progress = onFetchProgress;
  callbacks.push_transfer_progress = onPushProgress;
  callbacks.push_update_reference = onPushUpdate;
  callbacks.payload = &connection;
  return callbacks;
}

std::expected<void, QString> setOption(git_config *config, const char *name,
                                       bool value) {
  if (git_config_set_bool(config, name, value ? 1 : 0) != 0) {
    return failure();
  }
  return {};
}

std::expected<void, QString> configure(git_repository *repository) {
  git_config *all = nullptr;
  if (git_repository_config(&all, repository) != 0) {
    return failure();
  }
  const OwnedConfig allOwner(all);
  git_config *local = nullptr;
  if (git_config_open_level(&local, all, GIT_CONFIG_LEVEL_LOCAL) != 0) {
    return failure();
  }
  const OwnedConfig localOwner(local);
  for (const char *name : {"core.symlinks", "core.autocrlf", "core.filemode"}) {
    if (const auto set = setOption(local, name, false); !set) {
      return set;
    }
  }
  return {};
}

std::expected<void, QString> excludeTemporaryFiles(git_repository *repository) {
  const QString info =
      QFile::decodeName(git_repository_path(repository)) + u"info"_s;
  if (!QDir().mkpath(info)) {
    return std::unexpected(GitRepository::tr("Cannot make the folder %1")
                               .arg(QDir::toNativeSeparators(info)));
  }
  QFile exclude(info + u"/exclude"_s);
  if (exclude.exists() && !exclude.open(QIODevice::ReadOnly)) {
    return std::unexpected(exclude.errorString());
  }
  const QByteArray lines = exclude.isOpen() ? exclude.readAll() : QByteArray();
  exclude.close();
  if (lines.split('\n').contains(temporaryFiles)) {
    return {};
  }
  const QByteArray line =
      (lines.isEmpty() || lines.endsWith('\n') ? "" : "\n") +
      temporaryFiles.toByteArray() + '\n';
  if (!exclude.open(QIODevice::Append) || exclude.write(line) != line.size()) {
    return std::unexpected(exclude.errorString());
  }
  return {};
}

// A repository in `folder` with the configuration of the app. `branch` names
// its first branch.
std::expected<OwnedRepository, QString> initialized(const QString &folder,
                                                    const QByteArray &branch) {
  auto options = gitOptions(git_repository_init_options_init,
                            GIT_REPOSITORY_INIT_OPTIONS_VERSION);
  options.flags = GIT_REPOSITORY_INIT_MKPATH;
  options.initial_head = branch.isEmpty() ? nullptr : branch.constData();
  git_repository *made = nullptr;
  const int error = git_repository_init_ext(
      &made, QFile::encodeName(folder).constData(), &options);
  OwnedRepository repository(made);
  if (error != 0) {
    return failure();
  }
  if (const auto configured = configure(repository.get()); !configured) {
    return std::unexpected(configured.error());
  }
  if (const auto excluded = excludeTemporaryFiles(repository.get());
      !excluded) {
    return std::unexpected(excluded.error());
  }
  return repository;
}

int createForClone(git_repository **out, const char *path, int, void *) {
  auto repository = initialized(QFile::decodeName(path), {});
  if (!repository) {
    git_error_set_str(GIT_ERROR_OS, repository.error().toUtf8().constData());
    return -1;
  }
  *out = repository->release();
  return 0;
}

std::expected<OwnedReference, QString> lookup(git_repository *repository,
                                              const QByteArray &name) {
  git_reference *reference = nullptr;
  if (git_reference_lookup(&reference, repository, name.constData()) != 0) {
    return failure();
  }
  return OwnedReference(reference);
}

std::expected<QString, QString> localBranch(git_repository *repository) {
  const auto head = lookup(repository, "HEAD");
  if (!head) {
    return std::unexpected(head.error());
  }
  if (git_reference_type(head->get()) != GIT_REFERENCE_SYMBOLIC) {
    return std::unexpected(GitRepository::tr("The repository is on no branch"));
  }
  return withoutPrefix(git_reference_symbolic_target(head->get()));
}

std::optional<git_oid> referenceTarget(git_repository *repository,
                                       const QByteArray &name) {
  git_oid id{};
  if (git_reference_name_to_id(&id, repository, name.constData()) != 0) {
    return std::nullopt;
  }
  return id;
}

std::optional<git_oid> headCommit(git_repository *repository) {
  return referenceTarget(repository, "HEAD");
}

std::expected<OwnedCommit, QString> commitAt(git_repository *repository,
                                             const git_oid &id) {
  git_commit *commit = nullptr;
  if (git_commit_lookup(&commit, repository, &id) != 0) {
    return failure();
  }
  return OwnedCommit(commit);
}

std::expected<OwnedTree, QString> treeOf(git_repository *repository,
                                         const std::optional<git_oid> &commit) {
  if (!commit) {
    return OwnedTree();
  }
  const auto found = commitAt(repository, *commit);
  if (!found) {
    return std::unexpected(found.error());
  }
  git_tree *tree = nullptr;
  if (git_commit_tree(&tree, found->get()) != 0) {
    return failure();
  }
  return OwnedTree(tree);
}

GitChangeKind kindOf(git_delta_t status) {
  switch (status) {
  case GIT_DELTA_ADDED:
  case GIT_DELTA_UNTRACKED:
    return GitChangeKind::Added;
  case GIT_DELTA_DELETED:
    return GitChangeKind::Deleted;
  default:
    return GitChangeKind::Modified;
  }
}

QList<GitFileChange> changesOf(const git_diff *diff) {
  QList<GitFileChange> changes;
  const size_t count = git_diff_num_deltas(diff);
  changes.reserve(static_cast<qsizetype>(count));
  for (size_t number = 0; number < count; ++number) {
    const git_diff_delta *delta = git_diff_get_delta(diff, number);
    const GitChangeKind kind = kindOf(delta->status);
    const char *path = kind == GitChangeKind::Deleted ? delta->old_file.path
                                                      : delta->new_file.path;
    changes.append({.path = QString::fromUtf8(path), .kind = kind});
  }
  return changes;
}

// The files that differ between `before` and `after`. A null tree is empty.
std::expected<QList<GitFileChange>, QString>
changesBetween(git_repository *repository, git_tree *before, git_tree *after) {
  git_diff *diff = nullptr;
  if (git_diff_tree_to_tree(&diff, repository, before, after, nullptr) != 0) {
    return failure();
  }
  const OwnedDiff owner(diff);
  return changesOf(diff);
}

std::expected<OwnedIndex, QString> indexOf(git_repository *repository) {
  git_index *index = nullptr;
  if (git_repository_index(&index, repository) != 0) {
    return failure();
  }
  OwnedIndex owner(index);
  if (git_index_read(index, 0) != 0) {
    return failure();
  }
  return owner;
}

std::expected<GitGuard, QString> guardOf(git_repository *repository,
                                         const QString &folder) {
  const auto index = indexOf(repository);
  if (!index) {
    return std::unexpected(index.error());
  }
  const QDir root(folder);
  GitGuard guard;
  const size_t count = git_index_entrycount(index->get());
  for (size_t number = 0; number < count; ++number) {
    const git_index_entry *entry = git_index_get_byindex(index->get(), number);
    if (GIT_INDEX_ENTRY_STAGE(entry) != 0) {
      continue;
    }
    ++guard.tracked;
    if (!QFileInfo::exists(root.filePath(QString::fromUtf8(entry->path)))) {
      ++guard.missing;
    }
  }
  return guard;
}

bool blocks(GitGuard guard) {
  return guard.missing >= guardMinimum && guard.missing * 2 > guard.tracked;
}

std::expected<OwnedSignature, QString>
signatureOf(const GitSyncOptions &options) {
  const QString name =
      options.committer.name.isEmpty() ? u"QtZettel"_s : options.committer.name;
  const QString email = options.committer.email.isEmpty()
                            ? u"qtzettel@localhost"_s
                            : options.committer.email;
  git_signature *signature = nullptr;
  if (git_signature_new(&signature, name.toUtf8().constData(),
                        email.toUtf8().constData(),
                        options.now.toSecsSinceEpoch(),
                        options.now.offsetFromUtc() / secondsPerMinute) != 0) {
    return failure();
  }
  return OwnedSignature(signature);
}

QByteArray messageOf(const GitSyncOptions &options) {
  return replaceVariables(
             options.message,
             {.title = {}, .id = {}, .fileName = {}, .now = options.now})
      .toUtf8();
}

// The commit of `tree` with `parents`, which no reference names yet.
std::expected<git_oid, QString> makeCommit(git_repository *repository,
                                           const GitSyncOptions &options,
                                           git_tree *tree,
                                           QList<const git_commit *> parents) {
  const auto signature = signatureOf(options);
  if (!signature) {
    return std::unexpected(signature.error());
  }
  git_oid id{};
  if (git_commit_create(&id, repository, nullptr, signature->get(),
                        signature->get(), nullptr,
                        messageOf(options).constData(), tree,
                        static_cast<size_t>(parents.size()),
                        parents.isEmpty() ? nullptr : parents.data()) != 0) {
    return failure();
  }
  return id;
}

// Points the local branch at `commit`.
std::expected<void, QString> moveBranch(git_repository *repository,
                                        const git_oid &commit) {
  const auto branch = localBranch(repository);
  if (!branch) {
    return std::unexpected(branch.error());
  }
  git_reference *moved = nullptr;
  if (git_reference_create(&moved, repository,
                           branchReference(*branch).constData(), &commit, 1,
                           "sync") != 0) {
    return failure();
  }
  git_reference_free(moved);
  return {};
}

// Stages each change of the folder and commits it. Returns the files of the
// commit, or none when nothing changed.
std::expected<QList<GitFileChange>, QString>
commitChanges(git_repository *repository, const GitSyncOptions &options) {
  const auto index = indexOf(repository);
  if (!index) {
    return std::unexpected(index.error());
  }
  git_oid treeId{};
  if (git_index_add_all(index->get(), nullptr, GIT_INDEX_ADD_DEFAULT, nullptr,
                        nullptr) != 0 ||
      git_index_update_all(index->get(), nullptr, nullptr, nullptr) != 0 ||
      git_index_write(index->get()) != 0 ||
      git_index_write_tree(&treeId, index->get()) != 0) {
    return failure();
  }
  const std::optional<git_oid> head = headCommit(repository);
  const auto before = treeOf(repository, head);
  if (!before) {
    return std::unexpected(before.error());
  }
  git_tree *after = nullptr;
  if (git_tree_lookup(&after, repository, &treeId) != 0) {
    return failure();
  }
  const OwnedTree afterOwner(after);
  auto changes = changesBetween(repository, before->get(), after);
  if (!changes) {
    return std::unexpected(changes.error());
  }
  if (changes->isEmpty()) {
    return QList<GitFileChange>();
  }
  const auto parent = head ? commitAt(repository, *head)
                           : std::expected<OwnedCommit, QString>();
  if (!parent) {
    return std::unexpected(parent.error());
  }
  QList<const git_commit *> parents;
  if (*parent) {
    parents.append(parent->get());
  }
  const auto commit = makeCommit(repository, options, after, parents);
  if (!commit) {
    return std::unexpected(commit.error());
  }
  if (const auto moved = moveBranch(repository, *commit); !moved) {
    return std::unexpected(moved.error());
  }
  return *std::move(changes);
}

// The branch of the remote, and its commit after a fetch.
struct FetchedBranch {
  QString name;
  std::optional<git_oid> commit;
};

std::expected<QString, QString> remoteBranchName(git_remote *remote,
                                                 const QString &branch,
                                                 git_repository *repository) {
  if (!branch.isEmpty()) {
    return branch;
  }
  git_buf name{};
  const int error = git_remote_default_branch(&name, remote);
  if (error == GIT_ENOTFOUND) {
    return localBranch(repository);
  }
  if (error != 0) {
    return failure();
  }
  QString found = withoutPrefix(name.ptr);
  git_buf_dispose(&name);
  return found;
}

std::expected<OwnedRemote, QString> origin(git_repository *repository) {
  git_remote *remote = nullptr;
  if (git_remote_lookup(&remote, repository, remoteName) != 0) {
    return failure();
  }
  return OwnedRemote(remote);
}

// Fetches the branches of the remote over one connection.
std::expected<FetchedBranch, QString> fetch(git_repository *repository,
                                            const QString &branch,
                                            const GitTransfer &transfer) {
  const auto remote = origin(repository);
  if (!remote) {
    return std::unexpected(remote.error());
  }
  Connection connection =
      connectionFor(transfer, git_remote_url(remote->get()));
  const git_remote_callbacks callbacks = callbacksFor(connection);
  auto options = gitOptions(git_fetch_options_init, GIT_FETCH_OPTIONS_VERSION);
  options.callbacks = callbacks;
  if (git_remote_connect(remote->get(), GIT_DIRECTION_FETCH, &callbacks,
                         nullptr, nullptr) != 0) {
    return std::unexpected(failureOf(connection));
  }
  auto name = remoteBranchName(remote->get(), branch, repository);
  if (!name) {
    return std::unexpected(name.error());
  }
  if (git_remote_download(remote->get(), nullptr, &options) != 0 ||
      git_remote_update_tips(
          remote->get(), &callbacks, GIT_REMOTE_UPDATE_FETCHHEAD,
          GIT_REMOTE_DOWNLOAD_TAGS_UNSPECIFIED, nullptr) != 0) {
    return std::unexpected(failureOf(connection));
  }
  git_remote_disconnect(remote->get());
  return FetchedBranch{
      .name = *name,
      .commit = referenceTarget(repository, trackingReference(*name))};
}

git_checkout_options checkoutOptions(unsigned int strategy) {
  auto options =
      gitOptions(git_checkout_options_init, GIT_CHECKOUT_OPTIONS_VERSION);
  options.checkout_strategy = strategy;
  return options;
}

// Moves the folder, the index and the local branch from `current` to
// `next`. Files that changed after the last commit stop the move before it
// starts.
std::expected<QList<GitFileChange>, QString>
moveTo(git_repository *repository, const std::optional<git_oid> &current,
       const git_oid &next) {
  const auto before = treeOf(repository, current);
  const auto after = treeOf(repository, next);
  if (!before || !after) {
    return std::unexpected(!before ? before.error() : after.error());
  }
  auto changes = changesBetween(repository, before->get(), after->get());
  if (!changes) {
    return std::unexpected(changes.error());
  }
  git_object *target = nullptr;
  if (git_object_lookup(&target, repository, &next, GIT_OBJECT_COMMIT) != 0) {
    return failure();
  }
  const OwnedObject targetOwner(target);
  // A file that .gitignore names is a file of the user too.
  const git_checkout_options options =
      checkoutOptions(GIT_CHECKOUT_SAFE | GIT_CHECKOUT_DONT_OVERWRITE_IGNORED);
  if (git_checkout_tree(repository, target, &options) != 0) {
    return failure();
  }
  if (const auto moved = moveBranch(repository, next); !moved) {
    return std::unexpected(moved.error());
  }
  return *std::move(changes);
}

// GIT-08: in each conflict that the merge of lines leaves, the local file
// wins. A file that one side removed and the other changed stays.
std::expected<void, QString> resolveConflicts(git_index *index) {
  git_index_conflict_iterator *iterator = nullptr;
  if (git_index_conflict_iterator_new(&iterator, index) != 0) {
    return failure();
  }
  QList<std::pair<QByteArray, std::optional<git_index_entry>>> resolutions;
  {
    const Owned<git_index_conflict_iterator, git_index_conflict_iterator_free>
        owner(iterator);
    const git_index_entry *ancestor = nullptr;
    const git_index_entry *ours = nullptr;
    const git_index_entry *theirs = nullptr;
    while (git_index_conflict_next(&ancestor, &ours, &theirs, iterator) == 0) {
      const git_index_entry *kept = ours != nullptr ? ours : theirs;
      const git_index_entry *any = kept != nullptr ? kept : ancestor;
      resolutions.append({QByteArray(any->path), kept != nullptr
                                                     ? std::optional(*kept)
                                                     : std::nullopt});
    }
  }
  for (auto &[path, entry] : resolutions) {
    if (git_index_conflict_remove(index, path.constData()) != 0) {
      return failure();
    }
    if (!entry) {
      continue;
    }
    entry->path = path.constData();
    entry->flags =
        static_cast<uint16_t>(entry->flags & ~GIT_INDEX_ENTRY_STAGEMASK);
    if (git_index_add(index, &*entry) != 0) {
      return failure();
    }
  }
  return {};
}

std::expected<QByteArray, QString> blobBytes(git_repository *repository,
                                             const git_oid &id) {
  git_blob *blob = nullptr;
  if (git_blob_lookup(&blob, repository, &id) != 0) {
    return failure();
  }
  const OwnedBlob owner(blob);
  return QByteArray(static_cast<const char *>(git_blob_rawcontent(blob)),
                    static_cast<qsizetype>(git_blob_rawsize(blob)));
}

// The diff of `before` with `after`, with renames. A null tree is empty.
std::expected<OwnedDiff, QString>
renamesBetween(git_repository *repository, git_tree *before, git_tree *after) {
  git_diff *diff = nullptr;
  if (git_diff_tree_to_tree(&diff, repository, before, after, nullptr) != 0) {
    return failure();
  }
  OwnedDiff owner(diff);
  auto options =
      gitOptions(git_diff_find_options_init, GIT_DIFF_FIND_OPTIONS_VERSION);
  options.flags = GIT_DIFF_FIND_RENAMES;
  if (git_diff_find_similar(diff, &options) != 0) {
    return failure();
  }
  return owner;
}

// The commits of a merge, and the index of the merge in memory.
struct CommitMerge {
  git_repository *repository = nullptr;
  git_index *index = nullptr;
  const git_commit *ours = nullptr;
  const git_commit *theirs = nullptr;
};

// The diffs of the merge base of `merge` with each of its commits, with
// renames. With no merge base, the diffs of an empty tree.
std::expected<std::pair<OwnedDiff, OwnedDiff>, QString>
sideDiffs(const CommitMerge &merge) {
  git_oid baseId{};
  const int found =
      git_merge_base(&baseId, merge.repository, git_commit_id(merge.ours),
                     git_commit_id(merge.theirs));
  if (found != 0 && found != GIT_ENOTFOUND) {
    return failure();
  }
  const auto base = treeOf(merge.repository,
                           found == 0 ? std::optional(baseId) : std::nullopt);
  if (!base) {
    return std::unexpected(base.error());
  }
  const auto ours = treeOf(merge.repository, *git_commit_id(merge.ours));
  if (!ours) {
    return std::unexpected(ours.error());
  }
  const auto theirs = treeOf(merge.repository, *git_commit_id(merge.theirs));
  if (!theirs) {
    return std::unexpected(theirs.error());
  }
  auto oursDiff = renamesBetween(merge.repository, base->get(), ours->get());
  auto theirsDiff =
      renamesBetween(merge.repository, base->get(), theirs->get());
  if (!oursDiff || !theirsDiff) {
    return std::unexpected(!oursDiff ? oursDiff.error() : theirsDiff.error());
  }
  return std::pair(*std::move(oursDiff), *std::move(theirsDiff));
}

// A file that both sides of a merge changed or added.
struct BothChanged {
  // After the merge.
  QByteArray path;
  // None when both sides added the file.
  std::optional<git_oid> ancestor;
  git_oid ours{};
  git_oid theirs{};
  // Of the local file.
  uint32_t mode = 0;
  // The path in the base that the remote side renamed to `path`, and that the
  // local side left as it was. The merge removes it.
  QByteArray renamedAway;
  // Another file merges at `path`: the local file goes to a conflict copy.
  bool copiesOurs = false;
};

bool changesContent(const git_diff_delta *delta) {
  return (delta->status == GIT_DELTA_MODIFIED ||
          delta->status == GIT_DELTA_RENAMED) &&
         git_oid_equal(&delta->old_file.id, &delta->new_file.id) == 0;
}

// A file that both deltas changed from one path of the base. A file with two
// new names merges by lines.
std::optional<BothChanged> bothModified(const git_diff_delta *ours,
                                        const git_diff_delta *theirs) {
  if (theirs == nullptr ||
      git_oid_equal(&ours->new_file.id, &theirs->new_file.id) != 0) {
    return std::nullopt;
  }
  const QByteArrayView base(ours->old_file.path);
  const QByteArrayView oursPath(ours->new_file.path);
  const QByteArrayView theirsPath(theirs->new_file.path);
  if (oursPath != base && theirsPath != base && oursPath != theirsPath) {
    return std::nullopt;
  }
  return BothChanged{
      .path = (oursPath != base ? oursPath : theirsPath).toByteArray(),
      .ancestor = ours->old_file.id,
      .ours = ours->new_file.id,
      .theirs = theirs->new_file.id,
      .mode = ours->new_file.mode,
      .renamedAway = {},
      .copiesOurs = false};
}

std::optional<BothChanged> bothAdded(const git_diff_delta *ours,
                                     const git_diff_delta *theirs) {
  if (theirs == nullptr ||
      git_oid_equal(&ours->new_file.id, &theirs->new_file.id) != 0) {
    return std::nullopt;
  }
  return BothChanged{.path = QByteArray(ours->new_file.path),
                     .ancestor = std::nullopt,
                     .ours = ours->new_file.id,
                     .theirs = theirs->new_file.id,
                     .mode = ours->new_file.mode,
                     .renamedAway = {},
                     .copiesOurs = false};
}

// The deltas of one side, by the paths that the other side looks them up by.
struct SideDeltas {
  // By the path in the base.
  QHash<QByteArray, const git_diff_delta *> changed;
  // By the new path.
  QHash<QByteArray, const git_diff_delta *> added;
  // By the new path.
  QHash<QByteArray, const git_diff_delta *> renamed;
  // The paths in the base of the deltas that did not add a file.
  QSet<QByteArray> touched;
};

SideDeltas sideDeltasOf(const git_diff *side) {
  SideDeltas deltas;
  for (size_t number = 0; number < git_diff_num_deltas(side); ++number) {
    const git_diff_delta *delta = git_diff_get_delta(side, number);
    if (delta->status == GIT_DELTA_ADDED) {
      deltas.added.insert(delta->new_file.path, delta);
      continue;
    }
    deltas.touched.insert(delta->old_file.path);
    if (delta->status == GIT_DELTA_RENAMED) {
      deltas.renamed.insert(delta->new_file.path, delta);
    }
    if (changesContent(delta)) {
      deltas.changed.insert(delta->old_file.path, delta);
    }
  }
  return deltas;
}

// The file that the local `delta` added, when the remote side added a file at
// its path or renamed one to it. `touched` holds the paths in the base that the
// local side changed, removed or renamed.
std::optional<BothChanged> addedOnBothSides(const git_diff_delta *delta,
                                            const SideDeltas &other,
                                            const QSet<QByteArray> &touched) {
  const QByteArray path(delta->new_file.path);
  if (const git_diff_delta *added = other.added.value(path)) {
    return bothAdded(delta, added);
  }
  const git_diff_delta *renamed = other.renamed.value(path);
  std::optional<BothChanged> file = bothAdded(delta, renamed);
  if (file && !touched.contains(renamed->old_file.path)) {
    file->renamedAway = renamed->old_file.path;
  }
  return file;
}

// A file that one side added and the other one renamed to the same path
// merges as a file that both sides added. If another merge has that path too,
// the local added file goes to a conflict copy.
QList<BothChanged> bothChanged(const git_diff *ours, const git_diff *theirs) {
  const SideDeltas local = sideDeltasOf(ours);
  const SideDeltas other = sideDeltasOf(theirs);
  QList<BothChanged> files;
  files.reserve(static_cast<qsizetype>(
      std::min(git_diff_num_deltas(ours), git_diff_num_deltas(theirs))));
  for (size_t number = 0; number < git_diff_num_deltas(ours); ++number) {
    const git_diff_delta *delta = git_diff_get_delta(ours, number);
    std::optional<BothChanged> file;
    if (delta->status == GIT_DELTA_ADDED) {
      file = addedOnBothSides(delta, other, local.touched);
    } else if (changesContent(delta)) {
      file = bothModified(delta, other.changed.value(delta->old_file.path));
    }
    if (!file && delta->status == GIT_DELTA_RENAMED) {
      file = bothAdded(delta, other.added.value(delta->new_file.path));
    }
    if (file) {
      files.append(*std::move(file));
    }
  }
  QHash<QByteArray, int> merges;
  for (const BothChanged &file : std::as_const(files)) {
    ++merges[file.path];
  }
  for (BothChanged &file : files) {
    file.copiesOurs = !file.ancestor && merges.value(file.path) > 1;
  }
  return files;
}

std::expected<FileVersions, QString> versionsOf(git_repository *repository,
                                                const BothChanged &file) {
  FileVersions versions;
  if (file.ancestor) {
    auto ancestor = blobBytes(repository, *file.ancestor);
    if (!ancestor) {
      return std::unexpected(ancestor.error());
    }
    versions.ancestor = *std::move(ancestor);
  }
  auto ours = blobBytes(repository, file.ours);
  auto theirs = blobBytes(repository, file.theirs);
  if (!ours || !theirs) {
    return std::unexpected(!ours ? ours.error() : theirs.error());
  }
  versions.ours = *std::move(ours);
  versions.theirs = *std::move(theirs);
  return versions;
}

// An entry of an index in memory.
struct Entry {
  QByteArray path;
  git_oid id{};
  uint32_t mode = 0;
};

std::expected<void, QString> putEntry(git_index *index, const Entry &entry) {
  git_index_entry added{};
  added.mode = entry.mode;
  added.id = entry.id;
  added.path = entry.path.constData();
  if (git_index_add(index, &added) != 0) {
    return failure();
  }
  return {};
}

// NOTE-20: the path of the conflict copy of `path`, with a name that its
// folder in `index` does not hold.
QByteArray freeCopyPath(git_index *index, const QByteArray &path,
                        const QDateTime &now) {
  const qsizetype slash = path.lastIndexOf('/');
  const QByteArray folder = path.first(slash + 1);
  QStringList names;
  const size_t count = git_index_entrycount(index);
  names.reserve(static_cast<qsizetype>(count));
  for (size_t number = 0; number < count; ++number) {
    const QByteArrayView entry(git_index_get_byindex(index, number)->path);
    if (entry.startsWith(folder)) {
      const QByteArrayView rest = entry.sliced(folder.size());
      const qsizetype end = rest.indexOf('/');
      names.append(QString::fromUtf8(end < 0 ? rest : rest.first(end)));
    }
  }
  const QString name = FileNames::conflictCopyName(
      QString::fromUtf8(path.sliced(slash + 1)), now);
  return folder + FileNames(names).takeFileName(name).toUtf8();
}

// Puts the merge of the format of `file` into the index of `merge`, with a
// conflict copy of the remote file when the format keeps both files. False
// when no format merges the file.
std::expected<bool, QString> mergeFile(const CommitMerge &merge,
                                       const GitSyncOptions &options,
                                       const BothChanged &file) {
  const QString path = QString::fromUtf8(file.path);
  const DocumentFormat *format = options.formats->formatOf(
      QStringView(path).sliced(path.lastIndexOf(u'/') + 1));
  if (format == nullptr) {
    return false;
  }
  if (file.copiesOurs) {
    const auto copy = putEntry(
        merge.index, {.path = freeCopyPath(merge.index, file.path, options.now),
                      .id = file.ours,
                      .mode = file.mode});
    if (!copy) {
      return std::unexpected(copy.error());
    }
    return true;
  }
  const auto versions = versionsOf(merge.repository, file);
  if (!versions) {
    return std::unexpected(versions.error());
  }
  const std::optional<MergedFile> merged = format->merged(*versions);
  if (!merged) {
    return false;
  }
  git_oid blob{};
  if (git_blob_create_from_buffer(
          &blob, merge.repository, merged->bytes.constData(),
          static_cast<size_t>(merged->bytes.size())) != 0) {
    return failure();
  }
  if (const auto put = putEntry(
          merge.index, {.path = file.path, .id = blob, .mode = file.mode});
      !put) {
    return std::unexpected(put.error());
  }
  if (!merged->keepsTheirs) {
    return true;
  }
  const auto copy = putEntry(
      merge.index, {.path = freeCopyPath(merge.index, file.path, options.now),
                    .id = file.theirs,
                    .mode = file.mode});
  if (!copy) {
    return std::unexpected(copy.error());
  }
  return true;
}

// Puts the merge of each format into the index of `merge`, in place of the
// merge by lines. Returns the paths of the files that a format merged.
std::expected<QStringList, QString>
mergeByFormats(const CommitMerge &merge, const GitSyncOptions &options) {
  if (options.formats == nullptr) {
    return QStringList();
  }
  const auto diffs = sideDiffs(merge);
  if (!diffs) {
    return std::unexpected(diffs.error());
  }
  QStringList merged;
  const QList<BothChanged> files =
      bothChanged(diffs->first.get(), diffs->second.get());
  for (const BothChanged &file : files) {
    const auto done = mergeFile(merge, options, file);
    if (!done) {
      return std::unexpected(done.error());
    }
    if (!*done) {
      continue;
    }
    merged.append(QString::fromUtf8(file.path));
    if (!file.renamedAway.isEmpty() &&
        git_index_remove_bypath(merge.index, file.renamedAway.constData()) !=
            0) {
      return failure();
    }
  }
  return merged;
}

// A merge commit, and the files that a format merged in it.
struct MergeCommit {
  git_oid id{};
  QStringList merged;
};

// The merge commit of `ours` and `theirs`. No merge stays in progress.
std::expected<MergeCommit, QString> mergeCommit(git_repository *repository,
                                                const GitSyncOptions &options,
                                                const git_oid &ours,
                                                const git_oid &theirs) {
  const auto local = commitAt(repository, ours);
  const auto remote = commitAt(repository, theirs);
  if (!local || !remote) {
    return std::unexpected(!local ? local.error() : remote.error());
  }
  auto mergeOptions =
      gitOptions(git_merge_options_init, GIT_MERGE_OPTIONS_VERSION);
  mergeOptions.file_favor = GIT_MERGE_FILE_FAVOR_OURS;
  git_index *index = nullptr;
  if (git_merge_commits(&index, repository, local->get(), remote->get(),
                        &mergeOptions) != 0) {
    return failure();
  }
  const OwnedIndex indexOwner(index);
  if (const auto resolved = resolveConflicts(index); !resolved) {
    return std::unexpected(resolved.error());
  }
  auto merged = mergeByFormats({.repository = repository,
                                .index = index,
                                .ours = local->get(),
                                .theirs = remote->get()},
                               options);
  if (!merged) {
    return std::unexpected(merged.error());
  }
  git_oid treeId{};
  git_tree *tree = nullptr;
  if (git_index_write_tree_to(&treeId, index, repository) != 0 ||
      git_tree_lookup(&tree, repository, &treeId) != 0) {
    return failure();
  }
  const OwnedTree treeOwner(tree);
  const auto commit =
      makeCommit(repository, options, tree, {local->get(), remote->get()});
  if (!commit) {
    return std::unexpected(commit.error());
  }
  return MergeCommit{.id = *commit, .merged = *std::move(merged)};
}

// What the fetches, the merges and the pushes of one sync did.
struct Exchange {
  QList<GitFileChange> received;
  QStringList merged;
  // Why the remote refused the last push.
  QString refusal;
};

// GIT-07: brings the commit `theirs` of the remote into the local branch.
std::expected<void, QString> integrate(git_repository *repository,
                                       const GitSyncOptions &options,
                                       const git_oid &theirs,
                                       Exchange &exchange) {
  const std::optional<git_oid> ours = headCommit(repository);
  if (ours && (git_oid_equal(&*ours, &theirs) != 0 ||
               git_graph_descendant_of(repository, &*ours, &theirs) == 1)) {
    return {};
  }
  git_oid target = theirs;
  if (ours && git_graph_descendant_of(repository, &theirs, &*ours) != 1) {
    auto merged = mergeCommit(repository, options, *ours, theirs);
    if (!merged) {
      return std::unexpected(merged.error());
    }
    target = merged->id;
    exchange.merged.append(merged->merged);
  }
  const auto received = moveTo(repository, ours, target);
  if (!received) {
    return std::unexpected(received.error());
  }
  exchange.received.append(*received);
  return {};
}

enum class PushResult {
  Pushed,
  // The remote refused the push, because its branch moved.
  Refused,
};

std::expected<PushResult, QString> push(git_repository *repository,
                                        const QString &remoteBranch,
                                        const GitTransfer &transfer,
                                        Exchange &exchange) {
  report(transfer, {.stage = GitStage::Push, .done = 0, .total = 0});
  if (isCancelled(transfer)) {
    return std::unexpected(cancelled());
  }
  const auto local = localBranch(repository);
  const auto remote = origin(repository);
  if (!local || !remote) {
    return std::unexpected(!local ? local.error() : remote.error());
  }
  Connection connection =
      connectionFor(transfer, git_remote_url(remote->get()));
  auto options = gitOptions(git_push_options_init, GIT_PUSH_OPTIONS_VERSION);
  options.callbacks = callbacksFor(connection);
  QByteArray refspec =
      branchReference(*local) + ':' + branchReference(remoteBranch);
  std::array<char *, 1> refspecs{refspec.data()};
  const git_strarray specs{.strings = refspecs.data(), .count = 1};
  const int error = git_remote_push(remote->get(), &specs, &options);
  if (error == GIT_ENONFASTFORWARD) {
    exchange.refusal = gitMessage();
    return PushResult::Refused;
  }
  if (error != 0) {
    return std::unexpected(failureOf(connection));
  }
  if (connection.refusal == declinedByHook) {
    return std::unexpected(refusalOf(connection));
  }
  if (!connection.refusal.isEmpty()) {
    exchange.refusal = refusalOf(connection);
    return PushResult::Refused;
  }
  return PushResult::Pushed;
}

// One fetch, merge and push. Returns false when the remote refused the push
// because its branch moved.
std::expected<bool, QString> exchangeOnce(git_repository *repository,
                                          const GitSyncOptions &options,
                                          const GitTransfer &transfer,
                                          Exchange &exchange) {
  const auto fetched = fetch(repository, options.branch, transfer);
  if (!fetched) {
    return std::unexpected(fetched.error());
  }
  if (fetched->commit) {
    const auto integrated =
        integrate(repository, options, *fetched->commit, exchange);
    if (!integrated) {
      return std::unexpected(integrated.error());
    }
  }
  const std::optional<git_oid> head = headCommit(repository);
  if (!head ||
      (fetched->commit && git_oid_equal(&*head, &*fetched->commit) != 0)) {
    return true;
  }
  const auto pushed = push(repository, fetched->name, transfer, exchange);
  if (!pushed) {
    return std::unexpected(pushed.error());
  }
  return *pushed == PushResult::Pushed;
}

} // namespace

void GitRepository::Free::operator()(git_repository *repository) const {
  git_repository_free(repository);
}

GitRepository::GitRepository(git_repository *repository, QString folder)
    : m_repository(repository), m_folder(std::move(folder)) {}

GitRepository::GitRepository(GitRepository &&) noexcept = default;
GitRepository &GitRepository::operator=(GitRepository &&) noexcept = default;
GitRepository::~GitRepository() = default;

std::expected<GitRepository, QString>
GitRepository::init(const QString &folder, const GitRemote &remote) {
  const auto url = RemoteUrl::parse(remote.url);
  if (!url) {
    return std::unexpected(url.error());
  }
  auto repository = initialized(folder, remote.branch.toUtf8());
  if (!repository) {
    return std::unexpected(repository.error());
  }
  const QByteArray address = url->text().toUtf8();
  git_remote *origin = nullptr;
  if (git_remote_lookup(&origin, repository->get(), remoteName) == 0) {
    git_remote_free(origin);
    if (git_remote_set_url(repository->get(), remoteName,
                           address.constData()) != 0) {
      return failure();
    }
  } else if (git_remote_create(&origin, repository->get(), remoteName,
                               address.constData()) != 0) {
    return failure();
  } else {
    git_remote_free(origin);
  }
  return GitRepository(repository->release(), folder);
}

std::expected<GitRepository, QString>
GitRepository::clone(const GitRemote &remote, const QString &folder,
                     const GitTransfer &transfer) {
  const auto url = RemoteUrl::parse(remote.url);
  if (!url) {
    return std::unexpected(url.error());
  }
  if (!QDir(folder).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot |
                            QDir::Hidden | QDir::System)) {
    return std::unexpected(
        tr("The folder %1 is not empty").arg(QDir::toNativeSeparators(folder)));
  }
  const QByteArray urlText = url->text().toUtf8();
  Connection connection = connectionFor(transfer, urlText.constData());
  auto options = gitOptions(git_clone_options_init, GIT_CLONE_OPTIONS_VERSION);
  const QByteArray branch = remote.branch.toUtf8();
  options.checkout_branch = branch.isEmpty() ? nullptr : branch.constData();
  options.local = GIT_CLONE_NO_LOCAL;
  options.repository_cb = createForClone;
  options.fetch_opts.callbacks = callbacksFor(connection);
  git_repository *cloned = nullptr;
  const int error = git_clone(&cloned, urlText.constData(),
                              QFile::encodeName(folder).constData(), &options);
  OwnedRepository repository(cloned);
  if (error != 0 || isCancelled(transfer)) {
    const QString message = failureOf(connection);
    repository.reset();
    std::ignore = QDir(folder).removeRecursively();
    return std::unexpected(message);
  }
  return GitRepository(repository.release(), folder);
}

std::expected<GitRepository, QString>
GitRepository::open(const QString &folder) {
  git_repository *repository = nullptr;
  if (git_repository_open_ext(&repository,
                              QFile::encodeName(folder).constData(),
                              GIT_REPOSITORY_OPEN_NO_SEARCH, nullptr) != 0) {
    return failure();
  }
  return GitRepository(repository, folder);
}

std::expected<QString, QString> GitRepository::branch() const {
  return localBranch(m_repository.get());
}

std::expected<GitSyncResult, GitSyncError>
GitRepository::sync(const GitSyncOptions &options,
                    const GitTransfer &transfer) {
  git_repository *repository = m_repository.get();
  const auto guard = guardOf(repository, m_folder);
  if (!guard) {
    return std::unexpected(GitSyncError{.message = guard.error(),
                                        .committed = {},
                                        .merged = {},
                                        .received = {}});
  }
  GitSyncResult result{.blocked = blocks(*guard),
                       .guard = *guard,
                       .committed = {},
                       .merged = {},
                       .received = {}};
  if (result.blocked) {
    return result;
  }
  auto committed = commitChanges(repository, options);
  if (!committed) {
    return std::unexpected(GitSyncError{.message = committed.error(),
                                        .committed = {},
                                        .merged = {},
                                        .received = {}});
  }
  result.committed = *std::move(committed);
  Exchange exchange;
  const auto failed = [&result, &exchange](const QString &message) {
    return std::unexpected(GitSyncError{.message = message,
                                        .committed = result.committed,
                                        .merged = exchange.merged,
                                        .received = exchange.received});
  };
  for (int retry = 0; retry <= maxPushRetries; ++retry) {
    if (isCancelled(transfer)) {
      return failed(cancelled());
    }
    const auto done = exchangeOnce(repository, options, transfer, exchange);
    if (!done) {
      return failed(done.error());
    }
    if (*done) {
      result.merged = std::move(exchange.merged);
      result.received = std::move(exchange.received);
      return result;
    }
  }
  return failed(exchange.refusal);
}

std::expected<GitResetPlan, QString>
GitRepository::resetPlan(const QString &branch, const GitTransfer &transfer) {
  git_repository *repository = m_repository.get();
  const auto fetched = fetch(repository, branch, transfer);
  if (!fetched) {
    return std::unexpected(fetched.error());
  }
  if (!fetched->commit) {
    return std::unexpected(
        tr("The remote has no branch %1").arg(fetched->name));
  }
  const auto tree = treeOf(repository, fetched->commit);
  if (!tree) {
    return std::unexpected(tree.error());
  }
  git_diff *diff = nullptr;
  if (git_diff_tree_to_workdir_with_index(&diff, repository, tree->get(),
                                          nullptr) != 0) {
    return failure();
  }
  const OwnedDiff owner(diff);
  GitResetPlan plan{.commit =
                        QString::fromLatin1(git_oid_tostr_s(&*fetched->commit)),
                    .paths = {}};
  const QList<GitFileChange> changes = changesOf(diff);
  for (const GitFileChange &change : changes) {
    plan.paths.append(change.path);
  }
  return plan;
}

std::expected<void, QString> GitRepository::reset(const GitResetPlan &plan) {
  git_repository *repository = m_repository.get();
  git_oid id{};
  if (git_oid_fromstr(&id, plan.commit.toLatin1().constData()) != 0) {
    return failure();
  }
  git_object *target = nullptr;
  if (git_object_lookup(&target, repository, &id, GIT_OBJECT_COMMIT) != 0) {
    return failure();
  }
  const OwnedObject owner(target);
  const git_checkout_options options = checkoutOptions(GIT_CHECKOUT_FORCE);
  if (git_reset(repository, target, GIT_RESET_HARD, &options) != 0) {
    return failure();
  }
  return {};
}
