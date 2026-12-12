#pragma once

#include <QFuture>
#include <QHash>
#include <QString>
#include <QUuid>
#include <QtClassHelperMacros>

#include <expected>

// The key of the password or the token of the HTTPS remote of `repository`.
QString passwordKey(QUuid repository);

// D12: secrets by key. Each result arrives on the thread of the call, which
// runs an event loop.
class SecretStore {
public:
  SecretStore() = default;
  virtual ~SecretStore() = default;
  Q_DISABLE_COPY_MOVE(SecretStore)

  // An empty text for a key with no secret.
  [[nodiscard]] virtual QFuture<std::expected<QString, QString>>
  read(const QString &key) = 0;
  virtual QFuture<std::expected<void, QString>>
  write(const QString &key, const QString &secret) = 0;
  // A key with no secret is no error.
  virtual QFuture<std::expected<void, QString>> remove(const QString &key) = 0;
};

// Removes each secret of `repository`.
QFuture<std::expected<void, QString>> removeSecretsOf(SecretStore &store,
                                                      QUuid repository);

// The keychain of the system, through QtKeychain.
class KeychainStore final : public SecretStore {
public:
  // `service` names the secrets of the app in the keychain.
  explicit KeychainStore(QString service);
  ~KeychainStore() override = default;
  Q_DISABLE_COPY_MOVE(KeychainStore)

  [[nodiscard]] QFuture<std::expected<QString, QString>>
  read(const QString &key) override;
  QFuture<std::expected<void, QString>> write(const QString &key,
                                              const QString &secret) override;
  QFuture<std::expected<void, QString>> remove(const QString &key) override;

private:
  QString m_service;
};

// Secrets that live as long as the store, for tests.
class MemoryStore final : public SecretStore {
public:
  MemoryStore() = default;
  ~MemoryStore() override = default;
  Q_DISABLE_COPY_MOVE(MemoryStore)

  [[nodiscard]] QFuture<std::expected<QString, QString>>
  read(const QString &key) override;
  QFuture<std::expected<void, QString>> write(const QString &key,
                                              const QString &secret) override;
  QFuture<std::expected<void, QString>> remove(const QString &key) override;

private:
  QHash<QString, QString> m_secrets;
};
