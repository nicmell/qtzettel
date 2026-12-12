#include "synccontroller.h"

#include "githubclient.h"
#include "remoteurl.h"

#include <QVariant>

#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

QString textOf(const QVariantMap &setup, const QString &key) {
  return setup.value(key).toString().trimmed();
}

// The settings of `setup` over `base`.
SyncSettings settingsFrom(const QVariantMap &setup, SyncSettings base) {
  base.remoteUrl = textOf(setup, u"url"_s);
  base.branch = textOf(setup, u"branch"_s);
  base.userName = textOf(setup, u"userName"_s);
  if (textOf(setup, u"credential"_s) == u"github") {
    base.credential = CredentialKind::GitHub;
  } else {
    base.credential = textOf(setup, u"password"_s).isEmpty()
                          ? CredentialKind::None
                          : CredentialKind::Password;
  }
  base.committerName = textOf(setup, u"committerName"_s);
  base.committerEmail = textOf(setup, u"committerEmail"_s);
  if (const QString message = textOf(setup, u"commitMessage"_s);
      !message.isEmpty()) {
    base.commitMessage = message;
  }
  return base;
}

} // namespace

SyncController::SyncController(Workspace *workspace, SyncService *service,
                               SecretStore *secrets, QObject *parent)
    : QObject(parent), m_workspace(workspace), m_service(service),
      m_secrets(secrets) {
  connect(m_workspace, &Workspace::repositoriesChanged, this, [this] {
    m_service->setRepositories(m_workspace->repositories());
    Q_EMIT changed();
  });
  connect(m_workspace, &Workspace::repositoryChanged, this,
          &SyncController::changed);
  connect(m_workspace, &Workspace::refreshRequested, this,
          [this] { m_service->request(current(), SyncTrigger::Refresh); });
  connect(m_workspace, &Workspace::noteSaved, this, [this](QUuid repository) {
    m_service->request(repository, SyncTrigger::Save);
  });
  connect(m_service, &SyncService::stateChanged, this,
          [this](QUuid repository) {
            if (repository != current()) {
              return;
            }
            Q_EMIT changed();
            if (m_service->state(repository) == SyncState::Blocked) {
              Q_EMIT stopped();
            }
          });
}

bool SyncController::isConfigured() const {
  return !settings().remoteUrl.isEmpty();
}

SyncController::State SyncController::state() const {
  return static_cast<State>(m_service->state(current()));
}

QString SyncController::status() const {
  if (!isConfigured()) {
    return tr("Not synced");
  }
  switch (state()) {
  case State::Queued:
  case State::Running:
    return tr("Syncing");
  case State::Blocked:
    return tr("Sync stopped");
  case State::Failed:
    return tr("Sync failed: %1").arg(m_service->error(current()));
  case State::Idle:
    break;
  }
  return tr("Synced");
}

QString SyncController::remoteUrl() const { return settings().remoteUrl; }

QString SyncController::branch() const { return settings().branch; }

int SyncController::missingFiles() const {
  return static_cast<int>(m_service->guard(current()).missing);
}

int SyncController::trackedFiles() const {
  return static_cast<int>(m_service->guard(current()).tracked);
}

bool SyncController::scheduleTrigger() const {
  return settings().triggers.schedule;
}

void SyncController::setScheduleTrigger(bool enabled) {
  SyncSettings sync = settings();
  sync.triggers.schedule = enabled;
  saveSettings(sync);
}

bool SyncController::appStartTrigger() const {
  return settings().triggers.appStart;
}

void SyncController::setAppStartTrigger(bool enabled) {
  SyncSettings sync = settings();
  sync.triggers.appStart = enabled;
  saveSettings(sync);
}

bool SyncController::saveTrigger() const { return settings().triggers.save; }

void SyncController::setSaveTrigger(bool enabled) {
  SyncSettings sync = settings();
  sync.triggers.save = enabled;
  saveSettings(sync);
}

bool SyncController::refreshTrigger() const {
  return settings().triggers.refresh;
}

void SyncController::setRefreshTrigger(bool enabled) {
  SyncSettings sync = settings();
  sync.triggers.refresh = enabled;
  saveSettings(sync);
}

int SyncController::intervalMinutes() const {
  return settings().intervalMinutes;
}

void SyncController::setIntervalMinutes(int minutes) {
  SyncSettings sync = settings();
  sync.intervalMinutes = minutes;
  saveSettings(sync);
}

QList<int> SyncController::intervals() {
  return {syncIntervals.begin(), syncIntervals.end()};
}

QStringList SyncController::logLines() const {
  return m_service->logLines(current());
}

QStringList SyncController::resetFiles() const {
  return m_resetPlan ? m_resetPlan->paths : QStringList();
}

bool SyncController::isCloning() const { return !m_clone.isNull(); }

bool SyncController::usesGitHub() const {
  return settings().credential == CredentialKind::GitHub;
}

void SyncController::syncNow() {
  m_service->request(current(), SyncTrigger::Button);
}

void SyncController::connectRemote(const QVariantMap &setup) {
  const QUuid id = current();
  const SyncSettings sync = settingsFrom(setup, settings());
  if (const auto url = RemoteUrl::parse(sync.remoteUrl); !url) {
    Q_EMIT failed(url.error());
    return;
  }
  const QString password = textOf(setup, u"password"_s);
  if (!password.isEmpty()) {
    // The sync reads the secret after the write.
    std::ignore = m_secrets->write(passwordKey(id), password);
  }
  m_service->connectRemote(id, {.url = sync.remoteUrl, .branch = sync.branch})
      .then(this,
            [this, id, sync](const std::expected<void, QString> &initialized) {
              if (!initialized) {
                Q_EMIT failed(initialized.error());
                return;
              }
              m_workspace->saveSync(id, sync).then(
                  this, [this, id](const std::expected<void, QString> &saved) {
                    if (!saved) {
                      Q_EMIT failed(saved.error());
                      return;
                    }
                    Q_EMIT connected();
                    m_service->request(id, SyncTrigger::Button);
                  });
            });
}

void SyncController::clone(const QString &title, const QVariantMap &setup) {
  const SyncSettings sync = settingsFrom(setup, {});
  if (const auto url = RemoteUrl::parse(sync.remoteUrl); !url) {
    Q_EMIT cloneFailed(url.error());
    return;
  }
  if (!m_clone.isNull()) {
    return;
  }
  beginClone();
  runClone(title, setup);
}

void SyncController::cloneWhenReady(
    QFuture<std::expected<CloneRequest, QString>> prepared) {
  if (!m_clone.isNull()) {
    return;
  }
  beginClone();
  prepared.then(this,
                [this](const std::expected<CloneRequest, QString> &request) {
                  if (!request) {
                    endClone(request.error());
                  } else if (m_cloneCancelled) {
                    endClone(tr("Cancelled"));
                  } else {
                    runClone(request->title, request->setup);
                  }
                });
}

QUuid SyncController::beginClone() {
  m_clone = QUuid::createUuid();
  m_cloneCancelled = false;
  Q_EMIT cloningChanged();
  return m_clone;
}

void SyncController::runClone(const QString &title, const QVariantMap &setup) {
  const SyncSettings sync = settingsFrom(setup, {});
  if (const auto url = RemoteUrl::parse(sync.remoteUrl); !url) {
    endClone(url.error());
    return;
  }
  const QString password = textOf(setup, u"password"_s);
  loginFor(sync, password)
      .then(this,
            [this, title, sync](const std::expected<GitLogin, QString> &found) {
              if (!found) {
                endClone(found.error());
                return;
              }
              if (m_cloneCancelled) {
                endClone(tr("Cancelled"));
                return;
              }
              startClone(title, sync, *found);
            });
}

void SyncController::startClone(const QString &title, const SyncSettings &sync,
                                const GitLogin &login) {
  const QUuid id = m_clone;
  m_service->clone(id, {.url = sync.remoteUrl, .branch = sync.branch}, login)
      .then(this, [this, id, title, sync,
                   login](const std::expected<void, QString> &made) {
        if (!made) {
          endClone(made.error());
          return;
        }
        m_workspace->addRepository(title, id).then(
            this,
            [this, id, sync, login](const std::expected<void, QString> &added) {
              if (!added) {
                endClone(added.error());
                return;
              }
              if (!login.password.isEmpty()) {
                // The first sync reads the secret after the write.
                std::ignore = m_secrets->write(passwordKey(id), login.password);
              }
              m_workspace->saveSync(id, sync).then(
                  this, [this, id](const std::expected<void, QString> &saved) {
                    if (!saved) {
                      endClone(saved.error());
                      return;
                    }
                    m_workspace->setRepositoryId(
                        id.toString(QUuid::WithoutBraces));
                    endClone(QString());
                  });
            });
      });
}

QFuture<std::expected<GitLogin, QString>>
SyncController::loginFor(const SyncSettings &sync, const QString &password) {
  if (sync.credential == CredentialKind::GitHub) {
    return gitHubLogin(*m_secrets, sync.userName);
  }
  return QtFuture::makeReadyValueFuture(std::expected<GitLogin, QString>(
      GitLogin{.userName = sync.userName, .password = password}));
}

void SyncController::cancelClone() {
  m_cloneCancelled = true;
  m_service->cancelClone(m_clone);
}

void SyncController::planReset() {
  m_service->resetPlan(current()).then(
      this, [this](const std::expected<GitResetPlan, QString> &plan) {
        if (!plan) {
          Q_EMIT failed(plan.error());
          return;
        }
        m_resetPlan = *plan;
        Q_EMIT resetPlanned();
      });
}

void SyncController::reset() {
  if (!m_resetPlan) {
    return;
  }
  m_service->reset(current(), *m_resetPlan)
      .then(this, [this](const std::expected<void, QString> &done) {
        if (!done) {
          Q_EMIT failed(done.error());
          return;
        }
        Q_EMIT changed();
        Q_EMIT resetDone();
      });
}

QUuid SyncController::current() const {
  return QUuid::fromString(m_workspace->repositoryId());
}

SyncSettings SyncController::settings() const {
  const QUuid id = current();
  for (const Repository &repository : m_workspace->repositories()) {
    if (repository.id == id) {
      return repository.sync;
    }
  }
  return {};
}

void SyncController::saveSettings(const SyncSettings &sync) {
  m_workspace->saveSync(current(), sync)
      .then(this, [this](const std::expected<void, QString> &saved) {
        if (!saved) {
          Q_EMIT failed(saved.error());
        }
      });
}

void SyncController::endClone(const QString &message) {
  m_clone = QUuid();
  Q_EMIT cloningChanged();
  if (message.isEmpty()) {
    Q_EMIT cloned();
  } else {
    Q_EMIT cloneFailed(message);
  }
}

SyncActions::SyncActions(QObject *parent) : QObject(parent) {}

SyncController *SyncActions::controller() const { return m_controller; }

void SyncActions::setController(SyncController *controller) {
  if (controller == m_controller) {
    return;
  }
  m_controller = controller;
  Q_EMIT controllerChanged();
}

void SyncActions::syncNow() {
  if (m_controller) {
    m_controller->syncNow();
  }
}

void SyncActions::connectRemote(const QVariantMap &setup) {
  if (m_controller) {
    m_controller->connectRemote(setup);
  }
}

void SyncActions::clone(const QString &title, const QVariantMap &setup) {
  if (m_controller) {
    m_controller->clone(title, setup);
  }
}

void SyncActions::cancelClone() {
  if (m_controller) {
    m_controller->cancelClone();
  }
}

void SyncActions::planReset() {
  if (m_controller) {
    m_controller->planReset();
  }
}

void SyncActions::reset() {
  if (m_controller) {
    m_controller->reset();
  }
}
