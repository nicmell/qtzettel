#include "githubcontroller.h"

#include "textkey.h"

#include <QVariantMap>

#include <algorithm>
#include <functional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// The name of a repository without its owner.
QString nameOf(const QString &fullName) { return fullName.section(u'/', -1); }

// The committer name of `account`, which can have no name.
QString committerOf(const GitHubAccount &account) {
  return account.name.isEmpty() ? account.login : account.name;
}

} // namespace

GitHubController::GitHubController(GitHubContext context, QObject *parent)
    : QObject(parent), m_workspace(context.workspace),
      m_service(context.service), m_sync(context.sync),
      m_secrets(context.secrets), m_configuration(context.configuration),
      m_client(std::move(context.client)) {}

bool GitHubController::isSignedIn() const { return !login().isEmpty(); }

QString GitHubController::login() const {
  return m_configuration->gitHubAccount().login;
}

QString GitHubController::name() const {
  return m_configuration->gitHubAccount().name;
}

QString GitHubController::email() const {
  return m_configuration->gitHubAccount().email;
}

bool GitHubController::isBusy() const { return m_busy; }

GitHubRepositoryModel *GitHubController::repositories() {
  return &m_repositories;
}

QUrl GitHubController::tokenPage() {
  return QUrl(u"https://github.com/settings/tokens"_s);
}

void GitHubController::signIn(const QString &token) {
  const QString trimmed = token.trimmed();
  if (trimmed.isEmpty() || m_busy) {
    return;
  }
  setBusy(true);
  const int signIn = ++m_signIn;
  signInToGitHub(m_client, *m_secrets, trimmed)
      .then(this,
            [this,
             signIn](const std::expected<GitHubAccount, GitHubError> &account) {
              setBusy(false);
              if (signIn != m_signIn) {
                // A sign-out came after the write of the token.
                if (account) {
                  std::ignore = signOutOfGitHub(*m_secrets);
                }
                return;
              }
              if (!account) {
                fail(account.error().message);
                return;
              }
              m_configuration->setGitHubAccount(*account);
              Q_EMIT accountChanged();
            });
}

void GitHubController::signOut() {
  ++m_signIn;
  signOutOfGitHub(*m_secrets)
      .then(this, [this](const std::expected<void, QString> &removed) {
        if (!removed) {
          fail(removed.error());
          return;
        }
        m_configuration->setGitHubAccount({});
        m_repositories.setRepositories({});
        Q_EMIT accountChanged();
      });
}

void GitHubController::loadRepositories() {
  if (m_busy) {
    return;
  }
  setBusy(true);
  withToken([this](const QString &token) {
    m_client.repositories(token).then(
        this,
        [this](
            const std::expected<QList<GitHubRepository>, GitHubError> &listed) {
          setBusy(false);
          if (!listed) {
            fail(listed.error().message);
            return;
          }
          m_repositories.setRepositories(*listed);
        });
  });
}

void GitHubController::clone(int row) {
  if (const auto repository = m_repositories.at(row)) {
    const CloneRequest request = cloneRequestOf(*repository);
    m_sync->clone(request.title, request.setup);
  }
}

void GitHubController::createAndClone(const QString &name) {
  using Request = std::expected<CloneRequest, QString>;
  if (m_busy) {
    return;
  }
  setBusy(true);
  m_sync->cloneWhenReady(
      m_secrets->read(gitHubTokenKey())
          .then(this,
                [this, repositoryName = name.trimmed()](
                    const std::expected<QString, QString> &token)
                    -> QFuture<Request> {
                  if (!token || token->isEmpty()) {
                    return QtFuture::makeReadyValueFuture(
                        Request(std::unexpected(noToken(token))));
                  }
                  return m_client.create(*token, repositoryName)
                      .then(
                          this,
                          [this](
                              const std::expected<GitHubRepository, GitHubError>
                                  &created) -> Request {
                            setBusy(false);
                            if (!created) {
                              return std::unexpected(created.error().message);
                            }
                            return cloneRequestOf(*created);
                          });
                })
          .unwrap());
}

void GitHubController::publish(const QString &name) {
  const QUuid id = QUuid::fromString(m_workspace->repositoryId());
  const auto &repositories = m_workspace->repositories();
  const auto found = std::ranges::find(repositories, id, &Repository::id);
  if (m_busy || found == repositories.end()) {
    return;
  }
  const SyncSettings before = found->sync;
  if (!before.remoteUrl.isEmpty()) {
    fail(tr("The repository has a remote"));
    return;
  }
  setBusy(true);
  withToken([this, id, before,
             repositoryName = name.trimmed()](const QString &token) {
    m_client.create(token, repositoryName)
        .then(this,
              [this, id, before](
                  const std::expected<GitHubRepository, GitHubError> &created) {
                if (!created) {
                  setBusy(false);
                  fail(created.error().message);
                  return;
                }
                connectPublished(id, before, *created);
              });
  });
}

void GitHubController::setBusy(bool busy) {
  if (busy == m_busy) {
    return;
  }
  m_busy = busy;
  Q_EMIT busyChanged();
}

void GitHubController::fail(const QString &message) { Q_EMIT failed(message); }

QString
GitHubController::noToken(const std::expected<QString, QString> &token) {
  setBusy(false);
  if (!token) {
    return token.error();
  }
  if (isSignedIn()) {
    // The store lost the token of the account.
    m_configuration->setGitHubAccount({});
    m_repositories.setRepositories({});
    Q_EMIT accountChanged();
  }
  return tr("Sign in to GitHub first");
}

void GitHubController::withToken(
    const std::function<void(const QString &)> &next) {
  m_secrets->read(gitHubTokenKey())
      .then(this, [this, next](const std::expected<QString, QString> &token) {
        if (!token || token->isEmpty()) {
          fail(noToken(token));
          return;
        }
        next(*token);
      });
}

CloneRequest
GitHubController::cloneRequestOf(const GitHubRepository &repository) const {
  const GitHubAccount account = m_configuration->gitHubAccount();
  return {.title = freeTitle(nameOf(repository.fullName)),
          .setup = {{u"url"_s, repository.cloneUrl},
                    {u"credential"_s, u"github"_s},
                    {u"userName"_s, account.login},
                    {u"committerName"_s, committerOf(account)},
                    {u"committerEmail"_s, account.email}}};
}

void GitHubController::connectPublished(QUuid id, const SyncSettings &before,
                                        const GitHubRepository &repository) {
  const GitHubAccount account = m_configuration->gitHubAccount();
  SyncSettings sync = before;
  sync.remoteUrl = repository.cloneUrl;
  sync.branch = repository.defaultBranch;
  sync.userName = account.login;
  sync.credential = CredentialKind::GitHub;
  if (sync.committerName.isEmpty()) {
    sync.committerName = committerOf(account);
  }
  if (sync.committerEmail.isEmpty()) {
    sync.committerEmail = account.email;
  }
  m_service->connectRemote(id, {.url = sync.remoteUrl, .branch = sync.branch})
      .then(this, [this, id, before,
                   sync](const std::expected<void, QString> &initialized) {
        if (!initialized) {
          setBusy(false);
          fail(initialized.error());
          return;
        }
        m_workspace->saveSync(id, sync).then(
            this,
            [this, id, before](const std::expected<void, QString> &saved) {
              if (!saved) {
                setBusy(false);
                fail(saved.error());
                return;
              }
              watchFirstSync(id, before);
              m_service->request(id, SyncTrigger::Button);
            });
      });
}

void GitHubController::watchFirstSync(QUuid id, const SyncSettings &before) {
  disconnect(m_firstSync);
  m_firstSync = connect(
      m_service, &SyncService::stateChanged, this,
      [this, id, before](QUuid repository) {
        const SyncState state = m_service->state(id);
        if (repository != id || state == SyncState::Queued ||
            state == SyncState::Running) {
          return;
        }
        disconnect(m_firstSync);
        if (state == SyncState::Idle) {
          setBusy(false);
          Q_EMIT published();
          return;
        }
        const QString error = state == SyncState::Failed
                                  ? m_service->error(id)
                                  : tr("The guard stopped the first sync");
        m_workspace->saveSync(id, before)
            .then(this, [this, error](const std::expected<void, QString> &) {
              setBusy(false);
              fail(error);
            });
      });
}

QString GitHubController::freeTitle(const QString &base) const {
  const auto taken = [this](const QString &title) {
    const QString key = comparisonKey(title);
    return std::ranges::any_of(m_workspace->repositories(),
                               [&key](const Repository &repository) {
                                 return comparisonKey(repository.title) == key;
                               });
  };
  QString title = base;
  for (int number = 2; taken(title); ++number) {
    title = base + u' ' + QString::number(number);
  }
  return title;
}

GitHubActions::GitHubActions(QObject *parent) : QObject(parent) {}

GitHubController *GitHubActions::controller() const { return m_controller; }

void GitHubActions::setController(GitHubController *controller) {
  if (controller == m_controller) {
    return;
  }
  m_controller = controller;
  Q_EMIT controllerChanged();
}

void GitHubActions::signIn(const QString &token) {
  if (m_controller) {
    m_controller->signIn(token);
  }
}

void GitHubActions::signOut() {
  if (m_controller) {
    m_controller->signOut();
  }
}

void GitHubActions::loadRepositories() {
  if (m_controller) {
    m_controller->loadRepositories();
  }
}

void GitHubActions::clone(int row) {
  if (m_controller) {
    m_controller->clone(row);
  }
}

void GitHubActions::createAndClone(const QString &name) {
  if (m_controller) {
    m_controller->createAndClone(name);
  }
}

void GitHubActions::publish(const QString &name) {
  if (m_controller) {
    m_controller->publish(name);
  }
}
