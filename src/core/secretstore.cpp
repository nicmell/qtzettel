#include "secretstore.h"

#include <QPromise>
#include <qtkeychain/keychain.h>

#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

template <typename T> QFuture<T> readyFuture(T value) {
  return QtFuture::makeReadyValueFuture(std::move(value));
}

// Runs `job`, and gives `result` of the finished job to the future.
template <typename T, typename Result>
QFuture<T> started(QKeychain::Job *job, Result result) {
  auto promise = std::make_shared<QPromise<T>>();
  QFuture<T> future = promise->future();
  promise->start();
  QObject::connect(job, &QKeychain::Job::finished, job,
                   [promise, result](QKeychain::Job *finished) {
                     promise->addResult(result(*finished));
                     promise->finish();
                   });
  job->start();
  return future;
}

std::expected<void, QString> outcomeOf(const QKeychain::Job &job) {
  if (job.error() != QKeychain::NoError &&
      job.error() != QKeychain::EntryNotFound) {
    return std::unexpected(job.errorString());
  }
  return {};
}

} // namespace

QString passwordKey(QUuid repository) {
  return u"git/"_s + repository.toString(QUuid::WithoutBraces) + u"/password"_s;
}

QFuture<std::expected<void, QString>> removeSecretsOf(SecretStore &store,
                                                      QUuid repository) {
  return store.remove(passwordKey(repository));
}

KeychainStore::KeychainStore(QString service) : m_service(std::move(service)) {}

QFuture<std::expected<QString, QString>>
KeychainStore::read(const QString &key) {
  auto *job = new QKeychain::ReadPasswordJob(m_service);
  job->setKey(key);
  return started<std::expected<QString, QString>>(
      job,
      [job](const QKeychain::Job &finished) -> std::expected<QString, QString> {
        if (finished.error() == QKeychain::EntryNotFound) {
          return QString();
        }
        if (finished.error() != QKeychain::NoError) {
          return std::unexpected(finished.errorString());
        }
        return job->textData();
      });
}

QFuture<std::expected<void, QString>>
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
KeychainStore::write(const QString &key, const QString &secret) {
  auto *job = new QKeychain::WritePasswordJob(m_service);
  job->setKey(key);
  job->setTextData(secret);
  return started<std::expected<void, QString>>(job, outcomeOf);
}

QFuture<std::expected<void, QString>>
KeychainStore::remove(const QString &key) {
  auto *job = new QKeychain::DeletePasswordJob(m_service);
  job->setKey(key);
  return started<std::expected<void, QString>>(job, outcomeOf);
}

QFuture<std::expected<QString, QString>> MemoryStore::read(const QString &key) {
  return readyFuture<std::expected<QString, QString>>(m_secrets.value(key));
}

QFuture<std::expected<void, QString>>
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
MemoryStore::write(const QString &key, const QString &secret) {
  m_secrets.insert(key, secret);
  return readyFuture(std::expected<void, QString>());
}

QFuture<std::expected<void, QString>> MemoryStore::remove(const QString &key) {
  m_secrets.remove(key);
  return readyFuture(std::expected<void, QString>());
}
