#include "knownhosts.h"

#include "fileoperations.h"

#include <StorageKit/Dir.h>

#include <QByteArrayList>
#include <QByteArrayView>
#include <QCryptographicHash>
#include <QMutex>
#include <QMutexLocker>
#include <QtEndian>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr qsizetype uint32Size = 4;

// The known hosts of each data folder change under it.
QMutex &fileMutex() {
  static QMutex mutex;
  return mutex;
}

std::expected<QByteArray, QString> readKnownHosts(const AppPaths &paths) {
  const StorageKit::Dir data(paths.baseUrl());
  if (!data.exists(AppPaths::knownHosts())) {
    return QByteArray();
  }
  return readFile(data, AppPaths::knownHosts());
}

std::expected<void, QString> writeKnownHosts(const AppPaths &paths,
                                             const QByteArray &bytes) {
  StorageKit::Dir data(paths.baseUrl());
  if (const auto made = makeFolders(data, parentOf(AppPaths::knownHosts()));
      !made) {
    return made;
  }
  const auto written = safeWrite(data, AppPaths::knownHosts(), bytes);
  if (!written) {
    return std::unexpected(written.error());
  }
  return {};
}

// The fields of a line with a key: the hosts, the type and the key. None for
// a comment, a marker such as @revoked, or a hashed host, which the app never
// writes.
QByteArrayList fieldsOf(const QByteArray &line) {
  const QByteArray simple = line.simplified();
  if (simple.isEmpty() || simple.startsWith('#') || simple.startsWith('@') ||
      simple.startsWith('|')) {
    return {};
  }
  const QByteArrayList fields = simple.split(' ');
  return fields.size() < 3 ? QByteArrayList() : fields;
}

QList<HostKey> keysOf(const QByteArray &bytes) {
  QList<HostKey> keys;
  const QByteArrayList lines = bytes.split('\n');
  for (const QByteArray &line : lines) {
    const QByteArrayList fields = fieldsOf(line);
    if (fields.isEmpty()) {
      continue;
    }
    const auto key = QByteArray::fromBase64Encoding(
        fields.at(2), QByteArray::AbortOnBase64DecodingErrors);
    if (!key) {
      continue;
    }
    const QByteArrayList hosts = fields.at(0).split(',');
    for (const QByteArray &host : hosts) {
      keys.append({.host = QString::fromUtf8(host),
                   .type = QString::fromLatin1(fields.at(1)),
                   .key = *key});
    }
  }
  return keys;
}

// As OpenSSH does, host names compare with no case.
bool sameHost(const QString &one, const QString &other) {
  return one.compare(other, Qt::CaseInsensitive) == 0;
}

bool namesHost(const QByteArray &line, const QString &host) {
  const QByteArrayList fields = fieldsOf(line);
  if (fields.isEmpty()) {
    return false;
  }
  const QByteArrayList hosts = fields.at(0).split(',');
  return std::ranges::any_of(hosts, [&host](const QByteArray &named) {
    return sameHost(QString::fromUtf8(named), host);
  });
}

} // namespace

QString fingerprintOf(const HostKey &key) {
  return u"SHA256:"_s +
         QString::fromLatin1(
             QCryptographicHash::hash(key.key, QCryptographicHash::Sha256)
                 .toBase64(QByteArray::Base64Encoding |
                           QByteArray::OmitTrailingEquals));
}

HostKey hostKeyOf(const QString &host, const QByteArray &key) {
  QString type;
  if (key.size() >= uint32Size) {
    const auto size = qFromBigEndian<quint32>(key.constData());
    if (std::cmp_less_equal(size, key.size() - uint32Size)) {
      type = QString::fromLatin1(key.sliced(uint32Size, size));
    }
  }
  return {.host = host, .type = type, .key = key};
}

KnownHosts::KnownHosts(AppPaths paths) : m_paths(std::move(paths)) {}

std::expected<QList<HostKey>, QString> KnownHosts::keys() const {
  const QMutexLocker locker(&fileMutex());
  return readKnownHosts(m_paths).transform(keysOf);
}

std::expected<void, QString> KnownHosts::remove(const QString &host) {
  const QMutexLocker locker(&fileMutex());
  const auto bytes = readKnownHosts(m_paths);
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  QByteArrayList lines = bytes->split('\n');
  lines.removeIf(
      [&host](const QByteArray &line) { return namesHost(line, host); });
  return writeKnownHosts(m_paths, lines.join('\n'));
}

std::expected<void, QString>
KnownHosts::check(const HostKey &key, const HostKeyQuestion &question) {
  {
    const auto known = keys();
    if (!known) {
      return std::unexpected(known.error());
    }
    const auto sameType = [&key](const HostKey &other) {
      return sameHost(other.host, key.host) && other.type == key.type;
    };
    if (std::ranges::any_of(*known, [&](const HostKey &other) {
          return sameType(other) && other.key == key.key;
        })) {
      return {};
    }
    // As OpenSSH does, a key of a type with no key on file is a question.
    const bool changed = std::ranges::any_of(*known, sameType);
    if (changed) {
      return std::unexpected(
          tr("The host key of %1 changed. If the server has a new key, remove "
             "the old one on the page of the SSH keys")
              .arg(key.host));
    }
  }
  // The question can wait for the user, so the file stays free.
  if (!question || !question(key)) {
    return std::unexpected(tr("The host %1 is not trusted").arg(key.host));
  }
  const QMutexLocker locker(&fileMutex());
  auto bytes = readKnownHosts(m_paths);
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  if (!bytes->isEmpty() && !bytes->endsWith('\n')) {
    bytes->append('\n');
  }
  bytes->append(key.host.toUtf8() + ' ' + key.type.toLatin1() + ' ' +
                key.key.toBase64() + '\n');
  return writeKnownHosts(m_paths, *bytes);
}
