#include "gitcredentials.h"

#include <QByteArray>

#include <git2/credential.h>
#include <git2/errors.h>
#include <git2/sys/errors.h>

#include <utility>

namespace {

constexpr auto passwordType =
    static_cast<unsigned int>(GIT_CREDENTIAL_USERPASS_PLAINTEXT);
constexpr auto keyType = static_cast<unsigned int>(GIT_CREDENTIAL_SSH_MEMORY);

// libgit2 asks again after each refusal of the remote.
int refusal(const QString &message) {
  git_error_set_str(GIT_ERROR_NET, message.toUtf8().constData());
  return GIT_EAUTH;
}

} // namespace

GitCredentials::GitCredentials(GitLogin login) : m_login(std::move(login)) {}

int GitCredentials::answer(git_credential **out, const char *userNameOfUrl,
                           unsigned int allowedTypes) {
  if ((allowedTypes & keyType) != 0 && !m_login.privateKey.isEmpty()) {
    return answerWithKey(out, userNameOfUrl);
  }
  if ((allowedTypes & passwordType) == 0 || m_login.password.isEmpty()) {
    return GIT_PASSTHROUGH;
  }
  if ((m_answered & passwordType) != 0) {
    return refusal(tr("The remote refused the user name and the password"));
  }
  m_answered |= passwordType;
  const QByteArray user = m_login.userName.isEmpty()
                              ? QByteArray(userNameOfUrl)
                              : m_login.userName.toUtf8();
  return git_credential_userpass_plaintext_new(
      out, user.constData(), m_login.password.toUtf8().constData());
}

int GitCredentials::answerWithKey(git_credential **out,
                                  const char *userNameOfUrl) {
  if ((m_answered & keyType) != 0) {
    return refusal(tr("The remote refused the SSH key"));
  }
  if (userNameOfUrl == nullptr) {
    return refusal(tr("The SSH URL names no user"));
  }
  m_answered |= keyType;
  const QByteArray key = m_login.privateKey.toUtf8();
  const QByteArray passphrase = m_login.passphrase.toUtf8();
  // libssh2 makes the public key from the private one.
  return git_credential_ssh_key_memory_new(
      out, userNameOfUrl, nullptr, key.constData(),
      passphrase.isEmpty() ? nullptr : passphrase.constData());
}
