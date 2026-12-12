#pragma once

#include "apppaths.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QList>
#include <QString>

#include <expected>
#include <functional>

// D20: the host key that an SSH remote shows.
struct HostKey {
  // As the known hosts name it: the host, or [host]:port for a port other
  // than 22.
  QString host;
  // The name of the type in SSH, such as ssh-ed25519.
  QString type;
  // In the wire format of SSH.
  QByteArray key;

  friend bool operator==(const HostKey &, const HostKey &) = default;
};

// The key `key` of `host` in the wire format of SSH, with the type that it
// names.
HostKey hostKeyOf(const QString &host, const QByteArray &key);

// The fingerprint of `key` as OpenSSH prints it: SHA256: and the hash in
// Base64.
QString fingerprintOf(const HostKey &key);

// The answer of the user about the key of an unknown host: true trusts it.
using HostKeyQuestion = std::function<bool(const HostKey &)>;

// D20: the host keys that the user trusted, in the file AppPaths::knownHosts()
// of the data folder, in the format of OpenSSH. Each call reads the file.
class KnownHosts {
  Q_DECLARE_TR_FUNCTIONS(KnownHosts)

public:
  explicit KnownHosts(AppPaths paths);

  [[nodiscard]] std::expected<QList<HostKey>, QString> keys() const;
  // Removes each key of `host`.
  std::expected<void, QString> remove(const QString &host);
  // Passes a known key. Asks `question` about a host with no key of the type
  // of `key`, and adds the key that the user trusts. Refuses a host with
  // another key of that type.
  std::expected<void, QString> check(const HostKey &key,
                                     const HostKeyQuestion &question);

private:
  AppPaths m_paths;
};
