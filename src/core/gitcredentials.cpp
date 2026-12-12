#include "gitcredentials.h"

#include <QByteArray>

#include <git2/credential.h>
#include <git2/errors.h>
#include <git2/sys/errors.h>

#include <utility>

GitCredentials::GitCredentials(GitLogin login) : m_login(std::move(login)) {}

int GitCredentials::answer(git_credential **out, const char *userNameOfUrl,
                           unsigned int allowedTypes) {
  constexpr auto password =
      static_cast<unsigned int>(GIT_CREDENTIAL_USERPASS_PLAINTEXT);
  if ((allowedTypes & password) == 0 || m_login.password.isEmpty()) {
    return GIT_PASSTHROUGH;
  }
  if ((m_answered & password) != 0) {
    git_error_set_str(GIT_ERROR_NET,
                      tr("The remote refused the user name and the password")
                          .toUtf8()
                          .constData());
    return GIT_EAUTH;
  }
  m_answered |= password;
  const QByteArray user = m_login.userName.isEmpty()
                              ? QByteArray(userNameOfUrl)
                              : m_login.userName.toUtf8();
  return git_credential_userpass_plaintext_new(
      out, user.constData(), m_login.password.toUtf8().constData());
}
