#pragma once

#include "appconfiguration.h"
#include "githubclient.h"
#include "githubrepositorymodel.h"
#include "repository.h"
#include "secretstore.h"
#include "synccontroller.h"
#include "syncservice.h"
#include "workspace.h"

#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

// What GitHubController works with. Each pointer outlives the controller.
struct GitHubContext {
  Workspace *workspace = nullptr;
  SyncService *service = nullptr;
  SyncController *sync = nullptr;
  SecretStore *secrets = nullptr;
  AppConfiguration *configuration = nullptr;
  GitHubClient client;
};

// The GitHub account for QML, its repositories, the clone of one of them and
// the publish of the open repository. QML calls the actions through
// GitHubActions.
class GitHubController : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("main.cpp makes the GitHub controller")
  Q_PROPERTY(bool signedIn READ isSignedIn NOTIFY accountChanged FINAL)
  Q_PROPERTY(QString login READ login NOTIFY accountChanged FINAL)
  Q_PROPERTY(QString name READ name NOTIFY accountChanged FINAL)
  Q_PROPERTY(QString email READ email NOTIFY accountChanged FINAL)
  Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged FINAL)
  Q_PROPERTY(
      GitHubRepositoryModel *repositories READ repositories CONSTANT FINAL)
  Q_PROPERTY(QUrl tokenPage READ tokenPage CONSTANT FINAL)

public:
  explicit GitHubController(GitHubContext context, QObject *parent = nullptr);

  // GH-02
  [[nodiscard]] bool isSignedIn() const;
  [[nodiscard]] QString login() const;
  [[nodiscard]] QString name() const;
  [[nodiscard]] QString email() const;
  // A call to GitHub runs.
  [[nodiscard]] bool isBusy() const;
  [[nodiscard]] GitHubRepositoryModel *repositories();
  // The page of GitHub that makes personal access tokens.
  [[nodiscard]] static QUrl tokenPage();

  // GH-01
  void signIn(const QString &token);
  // GH-02: removes the token and the account.
  void signOut();
  // GH-03
  void loadRepositories();
  // GH-04: clones the shown repository of `row` as a new repository, through
  // SyncController::clone().
  void clone(int row);
  // Makes a private repository `name` on GitHub, and clones it. The cancel of
  // the clone also stops the clone after the create.
  void createAndClone(const QString &name);
  // GH-05: makes a private repository `name` on GitHub, sets it as the remote
  // of the open repository and syncs. A failure leaves no remote.
  void publish(const QString &name);

Q_SIGNALS:
  void accountChanged();
  void busyChanged();
  void failed(const QString &message);
  void published();

private:
  void setBusy(bool busy);
  void fail(const QString &message);
  // The message for a read of the token that gave none. Signs out an account
  // whose token the store lost.
  QString noToken(const std::expected<QString, QString> &token);
  // Gives the token to `next`, or fails with no token.
  void withToken(const std::function<void(const QString &)> &next);
  // The clone of `repository`, with a free title.
  [[nodiscard]] CloneRequest
  cloneRequestOf(const GitHubRepository &repository) const;
  void connectPublished(QUuid id, const SyncSettings &before,
                        const GitHubRepository &repository);
  // Waits for the first sync of the publish of `id`.
  void watchFirstSync(QUuid id, const SyncSettings &before);
  [[nodiscard]] QString freeTitle(const QString &base) const;

  QPointer<Workspace> m_workspace;
  QPointer<SyncService> m_service;
  QPointer<SyncController> m_sync;
  SecretStore *m_secrets;
  QPointer<AppConfiguration> m_configuration;
  GitHubClient m_client;
  GitHubRepositoryModel m_repositories;
  bool m_busy = false;
  // The number of the last sign-in or sign-out. The answer of an older
  // sign-in is dropped.
  int m_signIn = 0;
  QMetaObject::Connection m_firstSync;
};

// The actions of a GitHubController, for a QML file that declares it.
class GitHubActions : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(GitHubController *controller READ controller WRITE setController
                 NOTIFY controllerChanged FINAL)

public:
  explicit GitHubActions(QObject *parent = nullptr);

  [[nodiscard]] GitHubController *controller() const;
  void setController(GitHubController *controller);

  Q_INVOKABLE void signIn(const QString &token);
  Q_INVOKABLE void signOut();
  Q_INVOKABLE void loadRepositories();
  Q_INVOKABLE void clone(int row);
  Q_INVOKABLE void createAndClone(const QString &name);
  Q_INVOKABLE void publish(const QString &name);

Q_SIGNALS:
  void controllerChanged();

private:
  QPointer<GitHubController> m_controller;
};
