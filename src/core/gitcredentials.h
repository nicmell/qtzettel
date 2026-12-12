#pragma once

#include <QCoreApplication>
#include <QString>

struct git_credential;

// The secret of a remote, which the caller reads from the SecretStore before
// a call that talks to the remote.
struct GitLogin {
  // Empty: the user name of the URL.
  QString userName;
  // The password or the token of an HTTPS remote. Empty: no password.
  QString password;
  // GIT-06: the private key of an SSH remote, in PEM or in the OpenSSH
  // format. Empty: no key.
  QString privateKey{};
  // The passphrase of the private key, or empty.
  QString passphrase{};
};

// Answers the credential requests of libgit2 for one connection to a remote.
class GitCredentials {
  Q_DECLARE_TR_FUNCTIONS(GitCredentials)

public:
  explicit GitCredentials(GitLogin login);

  // Gives `out` a credential of one of `allowedTypes`, which are flags of
  // git_credential_t, and returns 0. libgit2 asks again for a kind that the
  // remote refused: then it returns an error.
  int answer(git_credential **out, const char *userNameOfUrl,
             unsigned int allowedTypes);

private:
  int answerWithKey(git_credential **out, const char *userNameOfUrl);

  GitLogin m_login;
  // The flags of git_credential_t that the connection got.
  unsigned int m_answered = 0;
};
