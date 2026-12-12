#pragma once

#include "gitcredentials.h"
#include "secretstore.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFuture>
#include <QList>
#include <QString>
#include <QUrl>

#include <expected>

class QNetworkAccessManager;

// GH-02: the account of a token.
struct GitHubAccount {
  QString login;
  // Empty when the account shows none.
  QString name;
  // Empty when the account shows none.
  QString email;
};

// GH-03
struct GitHubRepository {
  // The owner and the name, such as `octo-org/notes`.
  QString fullName;
  bool isPrivate = false;
  QString cloneUrl;
  QString defaultBranch;
};

struct GitHubError {
  enum class Kind {
    // GitHub refused the token.
    Token,
    // The request limit is reached until resetTime.
    Limit,
    // The token cannot create repositories.
    Permission,
    // A repository with the name exists.
    NameTaken,
    Unreachable,
    Other,
  };

  Kind kind = Kind::Other;
  // The text for the user.
  QString message;
  QDateTime resetTime;
};

template <typename T>
using GitHubResult = QFuture<std::expected<T, GitHubError>>;

// GH-01: the key of the token in the SecretStore.
QString gitHubTokenKey();

// Three calls of the REST API of GitHub. Each result arrives on the thread of
// the call, which runs an event loop.
class GitHubClient {
  Q_DECLARE_TR_FUNCTIONS(GitHubClient)

public:
  // `network` outlives the calls.
  explicit GitHubClient(QNetworkAccessManager *network,
                        QUrl baseUrl = defaultBaseUrl());

  [[nodiscard]] static QUrl defaultBaseUrl();

  [[nodiscard]] GitHubResult<GitHubAccount> account(const QString &token) const;
  // GH-03: all repositories that the token reaches, of each page.
  [[nodiscard]] GitHubResult<QList<GitHubRepository>>
  repositories(const QString &token) const;
  // GH-05: a new private repository of the account.
  [[nodiscard]] GitHubResult<GitHubRepository>
  create(const QString &token, const QString &name) const;

private:
  QNetworkAccessManager *m_network;
  QUrl m_baseUrl;
};

// GH-01: keeps `token` in `store` once GitHub accepts it. `store` outlives
// the call.
GitHubResult<GitHubAccount> signInToGitHub(const GitHubClient &client,
                                           SecretStore &store,
                                           const QString &token);
// GH-02: removes the token from `store`.
QFuture<std::expected<void, QString>> signOutOfGitHub(SecretStore &store);
// GH-06: the login of a remote of the kind CredentialKind::GitHub: `userName`
// with the token in `store`. Fails when `store` has no token.
QFuture<std::expected<GitLogin, QString>> gitHubLogin(SecretStore &store,
                                                      const QString &userName);
