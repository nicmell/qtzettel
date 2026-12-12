#pragma once

#include "keymanager.h"
#include "knownhosts.h"
#include "secretstore.h"
#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>

// D20: the known hosts, for QML.
class KnownHostListModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("KeyListModel owns the known hosts")

public:
  enum Role {
    HostRole = Qt::UserRole + 1,
    TypeRole,
    FingerprintRole,
  };

  explicit KnownHostListModel(QObject *parent = nullptr);

  void show(const QList<HostKey> &hosts);
  [[nodiscard]] QString hostAt(int index) const;

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

private:
  QList<HostKey> m_hosts;
};

// KEY-01 to KEY-03 and D20: the SSH keys and the known hosts, for QML. QML
// calls the actions through KeyActions.
class KeyListModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("SyncController owns the keys")
  Q_PROPERTY(KnownHostListModel *knownHosts READ knownHosts CONSTANT FINAL)

public:
  enum Role {
    KeyIdRole = Qt::UserRole + 1,
    NameRole,
    TypeRole,
    PublicKeyRole,
    CreatedRole,
  };

  // `secrets` outlives the model.
  KeyListModel(Workspace *workspace, SecretStore *secrets,
               QObject *parent = nullptr);

  // Reads the keys and the known hosts again.
  void load();
  // KEY-01
  void generate(const QString &name);
  // KEY-02
  void importKey(const QString &name, const QString &privateKey,
                 const QString &passphrase);
  // KEY-02: the user picks a key file, and keyFileRead() gives its text.
  void pickFile();
  // The titles of the repositories that sync with the key `key`.
  [[nodiscard]] QStringList usersOf(QUuid key) const;
  void remove(QUuid key);
  void removeHost(int index);
  [[nodiscard]] KnownHostListModel *knownHosts();

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void failed(const QString &message);
  void keyFileRead(const QString &text);
  // A generated or imported key is in the list.
  void added();

private:
  // Keeps the secrets of `pair`, then adds its key to the list.
  void add(const std::expected<SshKeyPair, QString> &pair);
  void show(const std::expected<QList<SshKey>, QString> &keys);
  void showHosts(const std::expected<QList<HostKey>, QString> &hosts);

  QPointer<Workspace> m_workspace;
  SecretStore *m_secrets;
  QList<SshKey> m_keys;
  KnownHostListModel m_hosts;
};

// The actions of a KeyListModel, for a QML file that declares it.
class KeyActions : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(
      KeyListModel *keys READ keys WRITE setKeys NOTIFY keysChanged FINAL)

public:
  explicit KeyActions(QObject *parent = nullptr);

  [[nodiscard]] KeyListModel *keys() const;
  void setKeys(KeyListModel *keys);

  Q_INVOKABLE void load();
  Q_INVOKABLE void generate(const QString &name);
  Q_INVOKABLE void importKey(const QString &name, const QString &privateKey,
                             const QString &passphrase);
  Q_INVOKABLE void pickFile();
  // `keyId` is the role keyId of a row.
  [[nodiscard]] Q_INVOKABLE QStringList usersOf(const QString &keyId) const;
  Q_INVOKABLE void remove(const QString &keyId);
  Q_INVOKABLE void removeHost(int index);

Q_SIGNALS:
  void keysChanged();

private:
  QPointer<KeyListModel> m_keys;
};
