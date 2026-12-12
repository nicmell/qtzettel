#include "keylistmodel.h"

#include <StorageKit/File.h>
#include <StorageKit/FileDialog.h>

#include <QDateTime>
#include <QIODevice>
#include <QUrl>
#include <QtConcurrentRun>

#include <optional>

using namespace Qt::StringLiterals;

namespace {

// More than any private key in PEM or in the OpenSSH format.
constexpr qint64 maxKeyFileSize = qint64{64} * 1024;

} // namespace

KnownHostListModel::KnownHostListModel(QObject *parent)
    : QAbstractListModel(parent) {}

void KnownHostListModel::show(const QList<HostKey> &hosts) {
  beginResetModel();
  m_hosts = hosts;
  endResetModel();
}

QString KnownHostListModel::hostAt(int index) const {
  return index >= 0 && index < m_hosts.size() ? m_hosts.at(index).host
                                              : QString();
}

int KnownHostListModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_hosts.size());
}

QVariant KnownHostListModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const HostKey &key = m_hosts.at(index.row());
  switch (role) {
  case HostRole:
    return key.host;
  case TypeRole:
    return key.type;
  case FingerprintRole:
    return fingerprintOf(key);
  default:
    return {};
  }
}

QHash<int, QByteArray> KnownHostListModel::roleNames() const {
  return {
      {HostRole, "host"}, {TypeRole, "type"}, {FingerprintRole, "fingerprint"}};
}

KeyListModel::KeyListModel(Workspace *workspace, SecretStore *secrets,
                           QObject *parent)
    : QAbstractListModel(parent), m_workspace(workspace), m_secrets(secrets) {
  load();
}

void KeyListModel::load() {
  if (!m_workspace) {
    return;
  }
  m_workspace->sshKeys().then(
      this, [this](const std::expected<QList<SshKey>, QString> &keys) {
        show(keys);
      });
  m_workspace->knownHosts().then(
      this, [this](const std::expected<QList<HostKey>, QString> &hosts) {
        showHosts(hosts);
      });
}

void KeyListModel::generate(const QString &name) {
  add(KeyManager::generate(name, QDateTime::currentDateTime()));
}

void KeyListModel::importKey(const QString &name, const QString &privateKey,
                             const QString &passphrase) {
  add(KeyManager::importKey(name, privateKey, passphrase,
                            QDateTime::currentDateTime()));
}

void KeyListModel::pickFile() {
  StorageKit::FileDialog::getOpenFileUrl().then(this, [this](const QUrl &url) {
    if (url.isEmpty()) {
      return;
    }
    QtConcurrent::run([url]() -> std::optional<QByteArray> {
      StorageKit::File file(url);
      if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
      }
      return file.read(maxKeyFileSize);
    }).then(this, [this](const std::optional<QByteArray> &bytes) {
      if (!bytes) {
        Q_EMIT failed(tr("The key file did not open"));
        return;
      }
      Q_EMIT keyFileRead(QString::fromUtf8(*bytes));
    });
  });
}

QStringList KeyListModel::usersOf(int row) const {
  if (!m_workspace || row < 0 || row >= m_keys.size()) {
    return {};
  }
  return KeyManager::usersOf(m_keys.at(row).id, m_workspace->repositories());
}

void KeyListModel::remove(int row) {
  if (!m_workspace || row < 0 || row >= m_keys.size()) {
    return;
  }
  const QUuid id = m_keys.at(row).id;
  m_workspace->removeSshKey(id).then(
      this, [this, id](const std::expected<QList<SshKey>, QString> &keys) {
        show(keys);
        if (!keys) {
          return;
        }
        KeyManager::removeSecrets(*m_secrets, id)
            .then(this, [this](const std::expected<void, QString> &removed) {
              if (!removed) {
                Q_EMIT failed(removed.error());
              }
            });
      });
}

void KeyListModel::removeHost(int index) {
  const QString host = m_hosts.hostAt(index);
  if (!m_workspace || host.isEmpty()) {
    return;
  }
  m_workspace->removeKnownHost(host).then(
      this, [this](const std::expected<QList<HostKey>, QString> &hosts) {
        showHosts(hosts);
      });
}

KnownHostListModel *KeyListModel::knownHosts() { return &m_hosts; }

int KeyListModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_keys.size());
}

QVariant KeyListModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const SshKey &key = m_keys.at(index.row());
  switch (role) {
  case KeyIdRole:
    return key.id.toString(QUuid::WithoutBraces);
  case NameRole:
    return key.name;
  case TypeRole:
    return key.type;
  case PublicKeyRole:
    return publicKeyLine(key);
  case CreatedRole:
    return key.created;
  default:
    return {};
  }
}

QHash<int, QByteArray> KeyListModel::roleNames() const {
  return {{KeyIdRole, "keyId"},
          {NameRole, "name"},
          {TypeRole, "type"},
          {PublicKeyRole, "publicKey"},
          {CreatedRole, "created"}};
}

void KeyListModel::add(const std::expected<SshKeyPair, QString> &pair) {
  if (!pair) {
    Q_EMIT failed(pair.error());
    return;
  }
  if (!m_workspace) {
    return;
  }
  KeyManager::storeSecrets(*m_secrets, *pair)
      .then(this, [this, key = pair->key](
                      const std::expected<void, QString> &stored) {
        if (!stored) {
          Q_EMIT failed(stored.error());
          return;
        }
        m_workspace->addSshKey(key).then(
            this, [this](const std::expected<QList<SshKey>, QString> &keys) {
              show(keys);
              if (keys) {
                Q_EMIT added();
              }
            });
      });
}

void KeyListModel::show(const std::expected<QList<SshKey>, QString> &keys) {
  if (!keys) {
    Q_EMIT failed(keys.error());
    return;
  }
  beginResetModel();
  m_keys = *keys;
  endResetModel();
}

void KeyListModel::showHosts(
    const std::expected<QList<HostKey>, QString> &hosts) {
  if (!hosts) {
    Q_EMIT failed(hosts.error());
    return;
  }
  m_hosts.show(*hosts);
}

KeyActions::KeyActions(QObject *parent) : QObject(parent) {}

KeyListModel *KeyActions::keys() const { return m_keys; }

void KeyActions::setKeys(KeyListModel *keys) {
  if (keys == m_keys) {
    return;
  }
  m_keys = keys;
  Q_EMIT keysChanged();
}

void KeyActions::load() {
  if (m_keys) {
    m_keys->load();
  }
}

void KeyActions::generate(const QString &name) {
  if (m_keys) {
    m_keys->generate(name);
  }
}

void KeyActions::importKey(const QString &name, const QString &privateKey,
                           const QString &passphrase) {
  if (m_keys) {
    m_keys->importKey(name, privateKey, passphrase);
  }
}

void KeyActions::pickFile() {
  if (m_keys) {
    m_keys->pickFile();
  }
}

QStringList KeyActions::usersOf(int row) const {
  return m_keys ? m_keys->usersOf(row) : QStringList();
}

void KeyActions::remove(int row) {
  if (m_keys) {
    m_keys->remove(row);
  }
}

void KeyActions::removeHost(int index) {
  if (m_keys) {
    m_keys->removeHost(index);
  }
}
