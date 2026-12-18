#pragma once

#include "keylistmodel.h"
#include "repository.h"
#include "secretstore.h"
#include "syncservice.h"
#include "workspace.h"

#include <QFuture>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUuid>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include <atomic>
#include <expected>
#include <memory>
#include <optional>

// The title and the setup of a clone.
struct CloneRequest {
  QString title;
  QVariantMap setup;
};

// The Git sync of the open repository, for QML: its state, its settings, its
// log, the setup of a remote, the clone of a new repository and the reset.
// QML calls the actions through SyncActions.
//
// A setup is a map with the keys url, branch, userName, password, credential,
// sshKey, privateKey, passphrase, committerName, committerEmail and
// commitMessage. A missing key is empty. The credential "github" takes the
// token of the GitHub account in place of the password. The credential "ssh"
// takes the key sshKey of the key manager, or with no sshKey the pasted
// privateKey and its passphrase.
class SyncController : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("main.cpp makes the sync controller")
  Q_PROPERTY(bool configured READ isConfigured NOTIFY changed FINAL)
  Q_PROPERTY(State state READ state NOTIFY changed FINAL)
  Q_PROPERTY(QString status READ status NOTIFY changed FINAL)
  Q_PROPERTY(QString remoteUrl READ remoteUrl NOTIFY changed FINAL)
  Q_PROPERTY(QString branch READ branch NOTIFY changed FINAL)
  Q_PROPERTY(int missingFiles READ missingFiles NOTIFY changed FINAL)
  Q_PROPERTY(int trackedFiles READ trackedFiles NOTIFY changed FINAL)
  Q_PROPERTY(bool scheduleTrigger READ scheduleTrigger WRITE setScheduleTrigger
                 NOTIFY changed FINAL)
  Q_PROPERTY(bool appStartTrigger READ appStartTrigger WRITE setAppStartTrigger
                 NOTIFY changed FINAL)
  Q_PROPERTY(bool saveTrigger READ saveTrigger WRITE setSaveTrigger NOTIFY
                 changed FINAL)
  Q_PROPERTY(bool refreshTrigger READ refreshTrigger WRITE setRefreshTrigger
                 NOTIFY changed FINAL)
  Q_PROPERTY(int intervalMinutes READ intervalMinutes WRITE setIntervalMinutes
                 NOTIFY changed FINAL)
  Q_PROPERTY(QList<int> intervals READ intervals CONSTANT FINAL)
  Q_PROPERTY(QStringList logLines READ logLines NOTIFY changed FINAL)
  Q_PROPERTY(QStringList resetFiles READ resetFiles NOTIFY resetPlanned FINAL)
  Q_PROPERTY(bool cloning READ isCloning NOTIFY cloningChanged FINAL)
  Q_PROPERTY(bool usesGitHub READ usesGitHub NOTIFY changed FINAL)
  Q_PROPERTY(bool usesSsh READ usesSsh NOTIFY changed FINAL)
  Q_PROPERTY(KeyListModel *keys READ keys CONSTANT FINAL)
  // D20: the host and the fingerprint of the oldest question about the key
  // of an unknown host.
  Q_PROPERTY(QString hostKeyHost READ hostKeyHost NOTIFY hostKeyAsked FINAL)
  Q_PROPERTY(QString hostKeyFingerprint READ hostKeyFingerprint NOTIFY
                 hostKeyAsked FINAL)

public:
  enum class State {
    Idle,
    Queued,
    Running,
    Blocked,
    Failed,
  };
  Q_ENUM(State)

  SyncController(Workspace *workspace, SyncService *service,
                 SecretStore *secrets, QObject *parent = nullptr);

  // NFR-01: the open repository has a remote.
  [[nodiscard]] bool isConfigured() const;
  [[nodiscard]] State state() const;
  [[nodiscard]] QString status() const;
  [[nodiscard]] QString remoteUrl() const;
  [[nodiscard]] QString branch() const;
  // GIT-09: the counts of the last stop of the guard.
  [[nodiscard]] int missingFiles() const;
  [[nodiscard]] int trackedFiles() const;
  [[nodiscard]] bool scheduleTrigger() const;
  void setScheduleTrigger(bool enabled);
  [[nodiscard]] bool appStartTrigger() const;
  void setAppStartTrigger(bool enabled);
  [[nodiscard]] bool saveTrigger() const;
  void setSaveTrigger(bool enabled);
  [[nodiscard]] bool refreshTrigger() const;
  void setRefreshTrigger(bool enabled);
  [[nodiscard]] int intervalMinutes() const;
  void setIntervalMinutes(int minutes);
  // SYNC-05
  [[nodiscard]] static QList<int> intervals();
  // SYNC-10: newest first.
  [[nodiscard]] QStringList logLines() const;
  // The files of the last plan of a reset.
  [[nodiscard]] QStringList resetFiles() const;
  [[nodiscard]] bool isCloning() const;
  // GH-06: the remote takes the token of the GitHub account.
  [[nodiscard]] bool usesGitHub() const;
  // GIT-06: the remote takes an SSH key.
  [[nodiscard]] bool usesSsh() const;
  [[nodiscard]] KeyListModel *keys();
  [[nodiscard]] QString hostKeyHost() const;
  [[nodiscard]] QString hostKeyFingerprint() const;

  // SYNC-04
  void syncNow();
  // Sets the remote of the open repository, and starts its first sync.
  void connectRemote(const QVariantMap &setup);
  // REPO-01: makes the repository `title`, a clone of the remote of `setup`.
  // The repository and its secret appear after the clone, so a failure, a
  // cancel or a quit leaves neither.
  void clone(const QString &title, const QVariantMap &setup);
  // A clone whose title and setup arrive with `prepared`, such as a
  // repository that GitHub makes first. A cancel before they arrive stops it.
  void cloneWhenReady(QFuture<std::expected<CloneRequest, QString>> prepared);
  void cancelClone();
  // Q-26: lists the files that a reset changes, in resetFiles.
  void planReset();
  // Q-26: resets to the plan of the last planReset().
  void reset();
  // GIT-06: the SSH remote of the open repository takes the key of `setup`,
  // with the keys sshKey, privateKey and passphrase of a setup.
  void changeKey(const QVariantMap &setup);
  // D20: answers the oldest question about the key of an unknown host.
  void answerHostKey(bool trust);

Q_SIGNALS:
  void changed();
  void cloningChanged();
  void failed(const QString &message);
  void connected();
  void keyChanged();
  void cloned();
  void cloneFailed(const QString &message);
  void resetPlanned();
  void resetDone();
  // GIT-09: the guard stopped a sync of the open repository.
  void stopped();
  // D20: the oldest question about the key of an unknown host changed: a new
  // one, or none.
  void hostKeyAsked();

private:
  [[nodiscard]] QUuid current() const;
  [[nodiscard]] SyncSettings settings() const;
  void saveSettings(const SyncSettings &sync);
  // Removes the pasted key of the repository `id`, which no setting names now.
  void removePastedKey(QUuid id);
  // Marks a clone as running, and gives its repository.
  QUuid beginClone();
  // Clones the remote of `setup` as the repository `title` of the clone that
  // runs.
  void runClone(const QString &title, const QVariantMap &setup);
  // Clones with `login`, then adds the repository and its secret.
  void startClone(const QString &title, const SyncSettings &sync,
                  const GitLogin &login);
  // Keeps the secret and the settings of the repository `id` of a clone, and
  // opens it.
  void keepClone(QUuid id, const SyncSettings &sync, const GitLogin &login);
  // The login of a clone with `sync` and `setup`.
  QFuture<std::expected<GitLogin, QString>> loginFor(const SyncSettings &sync,
                                                     const QVariantMap &setup);
  // Keeps the secret of `login` for the remote of `id`: a password, or a
  // pasted SSH key.
  QFuture<std::expected<void, QString>>
  storeSecret(QUuid id, const SyncSettings &sync, const GitLogin &login);
  // Makes the folder of `id` a Git repository with the remote of `sync`,
  // saves `sync` and syncs.
  void connectWith(QUuid id, const SyncSettings &sync);
  // Ends the clone that runs, with `message` as its failure if it has one.
  void endClone(const QString &message);

  QPointer<Workspace> m_workspace;
  QPointer<SyncService> m_service;
  SecretStore *m_secrets;
  KeyListModel m_keys;
  std::optional<GitResetPlan> m_resetPlan;
  // The repository of the clone that runs, or null.
  QUuid m_clone;
  // The user cancelled the clone that runs.
  bool m_cloneCancelled = false;
};

// The actions of a SyncController, for a QML file that declares it.
class SyncActions : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(SyncController *controller READ controller WRITE setController
                 NOTIFY controllerChanged FINAL)

public:
  explicit SyncActions(QObject *parent = nullptr);

  [[nodiscard]] SyncController *controller() const;
  void setController(SyncController *controller);

  Q_INVOKABLE void syncNow();
  Q_INVOKABLE void connectRemote(const QVariantMap &setup);
  Q_INVOKABLE void clone(const QString &title, const QVariantMap &setup);
  Q_INVOKABLE void cancelClone();
  Q_INVOKABLE void planReset();
  Q_INVOKABLE void reset();
  Q_INVOKABLE void changeKey(const QVariantMap &setup);
  Q_INVOKABLE void trustHost();
  Q_INVOKABLE void refuseHost();

Q_SIGNALS:
  void controllerChanged();

private:
  QPointer<SyncController> m_controller;
};
