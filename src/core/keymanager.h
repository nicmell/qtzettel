#pragma once

#include "apppaths.h"
#include "gitcredentials.h"
#include "repository.h"
#include "secretstore.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QFuture>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <expected>

// The keys of the private key and of its passphrase of the SSH key `key` in
// the SecretStore.
QString privateKeyKey(QUuid key);
QString passphraseKey(QUuid key);

// GIT-06: the login of a remote of the kind CredentialKind::Ssh: the private
// key `key` and its passphrase from `store`. Fails when `store` has no private
// key. `store` outlives the call.
QFuture<std::expected<GitLogin, QString>> sshLogin(SecretStore &store,
                                                   QUuid key);

// An SSH key of the key manager, as AppPaths::keys() holds it.
struct SshKey {
  QUuid id;
  // One line.
  QString name;
  // The name of the type in SSH: ssh-ed25519, ecdsa-sha2-nistp256,
  // ecdsa-sha2-nistp384, ecdsa-sha2-nistp521 or ssh-rsa.
  QString type;
  // In the wire format of SSH.
  QByteArray publicKey;
  QDateTime created;

  friend bool operator==(const SshKey &, const SshKey &) = default;
};

// KEY-03: the line of OpenSSH: the type, the key in Base64 and the name.
QString publicKeyLine(const SshKey &key);

// A key with its secrets, before they go to the SecretStore.
struct SshKeyPair {
  SshKey key;
  // In PEM or in the OpenSSH format.
  QString privateKey;
  // Empty for a key with no passphrase.
  QString passphrase;
};

// KEY-01 to KEY-03: the SSH keys of the app. The private keys and their
// passphrases are in the SecretStore. The file AppPaths::keys() of the data
// folder holds the rest.
class KeyManager {
  Q_DECLARE_TR_FUNCTIONS(KeyManager)

public:
  KeyManager() = delete;

  // KEY-01: a new ED25519 key in PEM, with no passphrase.
  static std::expected<SshKeyPair, QString> generate(const QString &name,
                                                     const QDateTime &now);
  // KEY-02: an ED25519, ECDSA or RSA key in PEM or in the OpenSSH format.
  // Refuses a key in PEM that `passphrase` does not open. OpenSSL cannot open
  // a key in the OpenSSH format with a passphrase: its passphrase meets its
  // first test at the first connection.
  static std::expected<SshKeyPair, QString> importKey(const QString &name,
                                                      const QString &privateKey,
                                                      const QString &passphrase,
                                                      const QDateTime &now);

  // With no file, no keys.
  static std::expected<QList<SshKey>, QString> load(const AppPaths &paths);
  // Adds `key` to the file, and gives the new list. Call it after
  // storeSecrets(), so that each key of the file has its secrets.
  static std::expected<QList<SshKey>, QString> add(const AppPaths &paths,
                                                   const SshKey &key);
  // Removes the key `id` from the file, and gives the new list. Call
  // removeSecrets() after it.
  static std::expected<QList<SshKey>, QString> remove(const AppPaths &paths,
                                                      QUuid id);

  // Writes the private key and the passphrase of `pair`. `store` outlives the
  // call.
  static QFuture<std::expected<void, QString>>
  storeSecrets(SecretStore &store, const SshKeyPair &pair);
  // `store` outlives the call.
  static QFuture<std::expected<void, QString>> removeSecrets(SecretStore &store,
                                                             QUuid key);

  // The titles of the repositories that sync with the key `key`.
  static QStringList usersOf(QUuid key, const QList<Repository> &repositories);
};
