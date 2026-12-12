#include "keymanager.h"

#include "fileoperations.h"

#include <StorageKit/Dir.h>

#include <QByteArrayView>
#include <QChar>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QtEndian>

#include <openssl/bio.h>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

struct OpenSslDeleter {
  void operator()(EVP_PKEY *key) const { EVP_PKEY_free(key); }
  void operator()(EVP_PKEY_CTX *context) const { EVP_PKEY_CTX_free(context); }
  void operator()(BIGNUM *number) const { BN_free(number); }
  void operator()(BIO *bio) const { std::ignore = BIO_free(bio); }
};
template <typename T> using OpenSslPointer = std::unique_ptr<T, OpenSslDeleter>;

constexpr QByteArrayView openSshBegin = "-----BEGIN OPENSSH PRIVATE KEY-----";
constexpr QByteArrayView openSshEnd = "-----END OPENSSH PRIVATE KEY-----";
// With its closing zero byte.
constexpr QByteArrayView openSshMagic("openssh-key-v1", 15);
constexpr qsizetype uint32Size = 4;
constexpr std::size_t ed25519KeySize = 32;
// An uncompressed point of P-521.
constexpr std::size_t maxPointSize = 133;
constexpr std::size_t maxGroupNameSize = 64;
constexpr unsigned char highBit = 0x80;

constexpr std::array keyTypes{
    QStringView(u"ssh-ed25519"),
    QStringView(u"ecdsa-sha2-nistp256"),
    QStringView(u"ecdsa-sha2-nistp384"),
    QStringView(u"ecdsa-sha2-nistp521"),
    QStringView(u"ssh-rsa"),
};

// The names of OpenSSL for the curves of SSH.
constexpr std::array curves{
    std::pair{QByteArrayView("prime256v1"), QByteArrayView("nistp256")},
    std::pair{QByteArrayView("secp384r1"), QByteArrayView("nistp384")},
    std::pair{QByteArrayView("secp521r1"), QByteArrayView("nistp521")},
};

QString idText(QUuid id) { return id.toString(QUuid::WithoutBraces); }

void appendUint32(QByteArray &wire, quint32 value) {
  std::array<char, uint32Size> bytes{};
  qToBigEndian(value, bytes.data());
  wire.append(bytes.data(), uint32Size);
}

void appendString(QByteArray &wire, QByteArrayView bytes) {
  appendUint32(wire, static_cast<quint32>(bytes.size()));
  wire.append(bytes);
}

void appendMpint(QByteArray &wire, const BIGNUM &number) {
  std::vector<unsigned char> bytes(
      static_cast<std::size_t>(BN_num_bytes(&number)));
  std::ignore = BN_bn2bin(&number, bytes.data());
  if (!bytes.empty() && (bytes.front() & highBit) != 0) {
    bytes.insert(bytes.begin(), 0);
  }
  appendString(wire, QByteArrayView(bytes));
}

// Reads the wire format of SSH.
class WireReader {
public:
  explicit WireReader(QByteArrayView data) : m_data(data) {}

  std::optional<quint32> uint32() {
    if (m_data.size() < uint32Size) {
      return std::nullopt;
    }
    const auto value = qFromBigEndian<quint32>(m_data.data());
    m_data = m_data.sliced(uint32Size);
    return value;
  }

  std::optional<QByteArrayView> string() {
    const auto size = uint32();
    if (!size || std::cmp_greater(*size, m_data.size())) {
      return std::nullopt;
    }
    const QByteArrayView bytes = m_data.first(*size);
    m_data = m_data.sliced(*size);
    return bytes;
  }

  bool startsWith(QByteArrayView prefix) {
    if (!m_data.startsWith(prefix)) {
      return false;
    }
    m_data = m_data.sliced(prefix.size());
    return true;
  }

private:
  QByteArrayView m_data;
};

struct PublicKey {
  QString type;
  QByteArray wire;
  bool encrypted = false;
};

std::expected<PublicKey, QString> unknownKey() {
  return std::unexpected(
      KeyManager::tr("This is no private key in PEM or in the OpenSSH format"));
}

std::expected<PublicKey, QString> otherType() {
  return std::unexpected(
      KeyManager::tr("The app takes ED25519, ECDSA and RSA keys only"));
}

std::expected<PublicKey, QString> missingPassphrase() {
  return std::unexpected(KeyManager::tr("The key needs its passphrase"));
}

std::expected<PublicKey, QString> ed25519KeyOf(EVP_PKEY &key) {
  std::array<unsigned char, ed25519KeySize> raw{};
  std::size_t size = raw.size();
  if (EVP_PKEY_get_raw_public_key(&key, raw.data(), &size) != 1 ||
      size != raw.size()) {
    return unknownKey();
  }
  PublicKey found{.type = u"ssh-ed25519"_s, .wire = {}};
  appendString(found.wire, "ssh-ed25519");
  appendString(found.wire, QByteArrayView(raw));
  return found;
}

std::expected<PublicKey, QString> rsaKeyOf(EVP_PKEY &key) {
  BIGNUM *exponent = nullptr;
  BIGNUM *modulus = nullptr;
  const bool read =
      EVP_PKEY_get_bn_param(&key, OSSL_PKEY_PARAM_RSA_E, &exponent) == 1 &&
      EVP_PKEY_get_bn_param(&key, OSSL_PKEY_PARAM_RSA_N, &modulus) == 1;
  const OpenSslPointer<BIGNUM> exponentOwner(exponent);
  const OpenSslPointer<BIGNUM> modulusOwner(modulus);
  if (!read) {
    return unknownKey();
  }
  PublicKey found{.type = u"ssh-rsa"_s, .wire = {}};
  appendString(found.wire, "ssh-rsa");
  appendMpint(found.wire, *exponent);
  appendMpint(found.wire, *modulus);
  return found;
}

std::expected<PublicKey, QString> ecdsaKeyOf(EVP_PKEY &key) {
  std::array<char, maxGroupNameSize> group{};
  std::size_t groupSize = 0;
  if (EVP_PKEY_get_utf8_string_param(&key, OSSL_PKEY_PARAM_GROUP_NAME,
                                     group.data(), group.size(),
                                     &groupSize) != 1) {
    return otherType();
  }
  const QByteArrayView groupName(group.data(),
                                 static_cast<qsizetype>(groupSize));
  const auto *const curve = std::ranges::find(
      curves, groupName, &decltype(curves)::value_type::first);
  if (curve == curves.end()) {
    return otherType();
  }
  std::ignore = EVP_PKEY_set_utf8_string_param(
      &key, OSSL_PKEY_PARAM_EC_POINT_CONVERSION_FORMAT, "uncompressed");
  std::array<unsigned char, maxPointSize> point{};
  std::size_t pointSize = 0;
  if (EVP_PKEY_get_octet_string_param(&key, OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY,
                                      point.data(), point.size(),
                                      &pointSize) != 1) {
    return unknownKey();
  }
  const QByteArray type = "ecdsa-sha2-" + curve->second.toByteArray();
  PublicKey found{.type = QString::fromLatin1(type), .wire = {}};
  appendString(found.wire, type);
  appendString(found.wire, curve->second);
  appendString(found.wire,
               QByteArrayView(point.data(), static_cast<qsizetype>(pointSize)));
  return found;
}

std::expected<PublicKey, QString> publicKeyOf(EVP_PKEY &key) {
  if (EVP_PKEY_is_a(&key, "ED25519") == 1) {
    return ed25519KeyOf(key);
  }
  if (EVP_PKEY_is_a(&key, "RSA") == 1) {
    return rsaKeyOf(key);
  }
  if (EVP_PKEY_is_a(&key, "EC") == 1) {
    return ecdsaKeyOf(key);
  }
  return otherType();
}

// What the passphrase callback of OpenSSL gets.
struct PassphraseRequest {
  QByteArray passphrase;
  bool asked = false;
};

int givePassphrase(char *buffer, int size, int, void *data) {
  auto *request = static_cast<PassphraseRequest *>(data);
  request->asked = true;
  if (request->passphrase.isEmpty() || request->passphrase.size() > size) {
    return -1;
  }
  std::ranges::copy(request->passphrase, buffer);
  return static_cast<int>(request->passphrase.size());
}

std::expected<PublicKey, QString> publicKeyOfPem(const QByteArray &text,
                                                 const QString &passphrase) {
  const OpenSslPointer<BIO> bio(
      BIO_new_mem_buf(text.constData(), static_cast<int>(text.size())));
  if (!bio) {
    return unknownKey();
  }
  PassphraseRequest request{.passphrase = passphrase.toUtf8()};
  const OpenSslPointer<EVP_PKEY> key(
      PEM_read_bio_PrivateKey(bio.get(), nullptr, &givePassphrase, &request));
  if (!key) {
    if (request.asked && passphrase.isEmpty()) {
      return missingPassphrase();
    }
    if (request.asked) {
      return std::unexpected(
          KeyManager::tr("The passphrase does not open the key"));
    }
    return unknownKey();
  }
  auto found = publicKeyOf(*key);
  if (found) {
    found->encrypted = request.asked;
  }
  return found;
}

// The public key of a key in the OpenSSH format, which the file holds in
// clear text also when a passphrase encrypts the private key.
std::expected<PublicKey, QString>
publicKeyOfOpenSsh(const QByteArray &text, const QString &passphrase) {
  const qsizetype begin = text.indexOf(openSshBegin);
  const qsizetype end = text.indexOf(openSshEnd);
  if (begin < 0 || end < begin) {
    return unknownKey();
  }
  QByteArray base64 = text.sliced(begin + openSshBegin.size(),
                                  end - begin - openSshBegin.size());
  base64.removeIf(
      [](char byte) { return QChar::isSpace(static_cast<uchar>(byte)); });
  const auto decoded = QByteArray::fromBase64Encoding(
      base64, QByteArray::AbortOnBase64DecodingErrors);
  if (!decoded) {
    return unknownKey();
  }
  WireReader reader(*decoded);
  const bool magic = reader.startsWith(openSshMagic);
  const auto cipher = reader.string();
  const auto kdf = reader.string();
  const auto kdfOptions = reader.string();
  const auto count = reader.uint32();
  const auto wire = reader.string();
  const auto secret = reader.string();
  if (!magic || !cipher || !kdf || !kdfOptions || count != 1U || !wire ||
      !secret) {
    return unknownKey();
  }
  const auto type = WireReader(*wire).string();
  if (!type) {
    return unknownKey();
  }
  PublicKey found{.type = QString::fromLatin1(*type),
                  .wire = wire->toByteArray(),
                  .encrypted = *cipher != "none"};
  if (!std::ranges::contains(keyTypes, QStringView(found.type))) {
    return otherType();
  }
  if (found.encrypted) {
    return passphrase.isEmpty() ? missingPassphrase() : found;
  }
  WireReader privatePart(*secret);
  const auto check = privatePart.uint32();
  if (!check || privatePart.uint32() != check ||
      privatePart.string() != *type) {
    return unknownKey();
  }
  return found;
}

std::expected<QByteArray, QString> pemOf(EVP_PKEY &key) {
  const OpenSslPointer<BIO> bio(BIO_new(BIO_s_mem()));
  if (!bio || PEM_write_bio_PrivateKey(bio.get(), &key, nullptr, nullptr, 0,
                                       nullptr, nullptr) != 1) {
    return std::unexpected(KeyManager::tr("OpenSSL wrote no key"));
  }
  QByteArray pem(static_cast<qsizetype>(BIO_ctrl_pending(bio.get())),
                 Qt::Uninitialized);
  if (BIO_read(bio.get(), pem.data(), static_cast<int>(pem.size())) !=
      pem.size()) {
    return std::unexpected(KeyManager::tr("OpenSSL wrote no key"));
  }
  return pem;
}

std::expected<SshKeyPair, QString>
pairOf(const QString &name, const QDateTime &now, PublicKey publicKey) {
  const QString keyName = name.simplified();
  if (keyName.isEmpty()) {
    return std::unexpected(KeyManager::tr("A key needs a name"));
  }
  return SshKeyPair{.key = {.id = QUuid::createUuid(),
                            .name = keyName,
                            .type = std::move(publicKey.type),
                            .publicKey = std::move(publicKey.wire),
                            .created = now},
                    .privateKey = {},
                    .passphrase = {}};
}

QJsonObject toJson(const SshKey &key) {
  return {
      {u"id"_s, idText(key.id)},
      {u"name"_s, key.name},
      {u"type"_s, key.type},
      {u"publicKey"_s, QString::fromLatin1(key.publicKey.toBase64())},
      {u"created"_s, key.created.toUTC().toString(Qt::ISODateWithMs)},
  };
}

SshKey keyFromJson(const QJsonObject &object) {
  return {
      .id = QUuid::fromString(object.value(u"id"_s).toString()),
      .name = object.value(u"name"_s).toString(),
      .type = object.value(u"type"_s).toString(),
      .publicKey = QByteArray::fromBase64(
          object.value(u"publicKey"_s).toString().toLatin1()),
      .created = QDateTime::fromString(object.value(u"created"_s).toString(),
                                       Qt::ISODateWithMs),
  };
}

std::expected<void, QString> save(const AppPaths &paths,
                                  const QList<SshKey> &keys) {
  QJsonArray items;
  for (const SshKey &key : keys) {
    items.append(toJson(key));
  }
  StorageKit::Dir data(paths.baseUrl());
  const auto written =
      safeWrite(data, AppPaths::keys(),
                QJsonDocument(QJsonObject{{u"keys"_s, items}}).toJson());
  if (!written) {
    return std::unexpected(written.error());
  }
  return {};
}

} // namespace

QString privateKeyKey(QUuid key) {
  return u"ssh/"_s + idText(key) + u"/private"_s;
}

QString passphraseKey(QUuid key) {
  return u"ssh/"_s + idText(key) + u"/passphrase"_s;
}

QFuture<std::expected<GitLogin, QString>> sshLogin(SecretStore &store,
                                                   QUuid key) {
  using Login = std::expected<GitLogin, QString>;
  return store.read(privateKeyKey(key))
      .then([&store, key](const std::expected<QString, QString> &privateKey) {
        if (!privateKey) {
          return QtFuture::makeReadyValueFuture(
              Login(std::unexpected(privateKey.error())));
        }
        if (privateKey->isEmpty()) {
          return QtFuture::makeReadyValueFuture(Login(std::unexpected(
              KeyManager::tr("The app has no private key for this remote. "
                             "Choose a key in the setup of the sync again"))));
        }
        return store.read(passphraseKey(key))
            .then([text = *privateKey](
                      const std::expected<QString, QString> &passphrase)
                      -> Login {
              if (!passphrase) {
                return std::unexpected(passphrase.error());
              }
              return GitLogin{.userName = {},
                              .password = {},
                              .privateKey = text,
                              .passphrase = *passphrase};
            });
      })
      .unwrap();
}

QString publicKeyLine(const SshKey &key) {
  return key.type + u' ' + QString::fromLatin1(key.publicKey.toBase64()) +
         u' ' + key.name;
}

std::expected<SshKeyPair, QString> KeyManager::generate(const QString &name,
                                                        const QDateTime &now) {
  const OpenSslPointer<EVP_PKEY_CTX> context(
      EVP_PKEY_CTX_new_from_name(nullptr, "ED25519", nullptr));
  EVP_PKEY *generated = nullptr;
  if (!context || EVP_PKEY_keygen_init(context.get()) != 1 ||
      EVP_PKEY_generate(context.get(), &generated) != 1) {
    ERR_clear_error();
    return std::unexpected(tr("OpenSSL made no key"));
  }
  const OpenSslPointer<EVP_PKEY> key(generated);
  auto publicKey = publicKeyOf(*key);
  auto pem = pemOf(*key);
  ERR_clear_error();
  if (!publicKey) {
    return std::unexpected(publicKey.error());
  }
  if (!pem) {
    return std::unexpected(pem.error());
  }
  auto pair = pairOf(name, now, std::move(*publicKey));
  if (pair) {
    pair->privateKey = QString::fromLatin1(*pem);
  }
  return pair;
}

std::expected<SshKeyPair, QString>
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
KeyManager::importKey(const QString &name, const QString &privateKey,
                      const QString &passphrase, const QDateTime &now) {
  QString text = privateKey;
  text.replace(u"\r\n"_s, u"\n"_s);
  text = text.trimmed() + u'\n';
  const QByteArray bytes = text.toUtf8();
  auto publicKey = bytes.contains(openSshBegin)
                       ? publicKeyOfOpenSsh(bytes, passphrase)
                       : publicKeyOfPem(bytes, passphrase);
  ERR_clear_error();
  if (!publicKey) {
    return std::unexpected(publicKey.error());
  }
  const bool encrypted = publicKey->encrypted;
  auto pair = pairOf(name, now, std::move(*publicKey));
  if (pair) {
    pair->privateKey = std::move(text);
    pair->passphrase = encrypted ? passphrase : QString();
  }
  return pair;
}

std::expected<QList<SshKey>, QString> KeyManager::load(const AppPaths &paths) {
  const StorageKit::Dir data(paths.baseUrl());
  if (!data.exists(AppPaths::keys())) {
    return QList<SshKey>();
  }
  const auto bytes = readFile(data, AppPaths::keys());
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  QJsonParseError parseError{};
  const QJsonDocument document = QJsonDocument::fromJson(*bytes, &parseError);
  if (parseError.error != QJsonParseError::NoError) {
    return std::unexpected(
        tr("%1 is not valid JSON: %2")
            .arg(AppPaths::keys(), parseError.errorString()));
  }
  const QJsonValue list = document.object().value(u"keys"_s);
  if (!document.isObject() || !list.isArray()) {
    return std::unexpected(
        tr("%1 holds no list of keys").arg(AppPaths::keys()));
  }
  QList<SshKey> keys;
  const QJsonArray items = list.toArray();
  keys.reserve(items.size());
  for (const QJsonValueConstRef item : items) {
    keys.append(keyFromJson(item.toObject()));
  }
  return keys;
}

std::expected<QList<SshKey>, QString> KeyManager::add(const AppPaths &paths,
                                                      const SshKey &key) {
  auto loaded = load(paths);
  if (!loaded) {
    return std::unexpected(loaded.error());
  }
  QList<SshKey> keys = std::move(*loaded);
  keys.append(key);
  if (const auto saved = save(paths, keys); !saved) {
    return std::unexpected(saved.error());
  }
  return keys;
}

std::expected<QList<SshKey>, QString> KeyManager::remove(const AppPaths &paths,
                                                         QUuid id) {
  auto loaded = load(paths);
  if (!loaded) {
    return std::unexpected(loaded.error());
  }
  QList<SshKey> keys = std::move(*loaded);
  keys.removeIf([id](const SshKey &key) { return key.id == id; });
  if (const auto saved = save(paths, keys); !saved) {
    return std::unexpected(saved.error());
  }
  return keys;
}

QFuture<std::expected<void, QString>>
KeyManager::storeSecrets(SecretStore &store, const SshKeyPair &pair) {
  return store.write(privateKeyKey(pair.key.id), pair.privateKey)
      .then([&store, id = pair.key.id, passphrase = pair.passphrase](
                const std::expected<void, QString> &written) {
        if (!written) {
          return QtFuture::makeReadyValueFuture(written);
        }
        return passphrase.isEmpty()
                   ? store.remove(passphraseKey(id))
                   : store.write(passphraseKey(id), passphrase);
      })
      .unwrap();
}

QFuture<std::expected<void, QString>>
KeyManager::removeSecrets(SecretStore &store, QUuid key) {
  return store.remove(privateKeyKey(key))
      .then([&store, key](const std::expected<void, QString> &removed) {
        if (!removed) {
          return QtFuture::makeReadyValueFuture(removed);
        }
        return store.remove(passphraseKey(key));
      })
      .unwrap();
}

QStringList KeyManager::usersOf(QUuid key,
                                const QList<Repository> &repositories) {
  QStringList titles;
  for (const Repository &repository : repositories) {
    if (repository.sync.credential == CredentialKind::Ssh &&
        repository.sync.sshKey == key) {
      titles.append(repository.title);
    }
  }
  return titles;
}
