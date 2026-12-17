#include "apppaths.h"
#include "keymanager.h"
#include "noteformats.h"
#include "repository.h"
#include "repositoryregistry.h"
#include "secretstore.h"
#include "sshkeys.h"
#include "testhelpers.h"

#include <QByteArray>
#include <QByteArrayList>
#include <QDir>
#include <QList>
#include <QObject>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {

// The lines of the Base64 body of a key in PEM.
QByteArrayList bodyLinesOf(QLatin1StringView privateKey) {
  QByteArrayList body;
  const QByteArrayList lines = QByteArray(privateKey.latin1()).split('\n');
  for (const QByteArray &line : lines) {
    if (!line.isEmpty() && !line.startsWith("-----") && !line.contains(':')) {
      body.append(line);
    }
  }
  return body;
}

} // namespace

class tst_KeyManager : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void knownPrivateKeyGivesItsKnownPublicKey_data();
  void knownPrivateKeyGivesItsKnownPublicKey();
  void generatedKeyLoadsAgain();
  void pemImportWithAWrongPassphraseIsRefused_data();
  void pemImportWithAWrongPassphraseIsRefused();
  void privateKeyIsOnlyInTheSecretStore();
  void removeOfAKeyInUseNamesItsRepositories();
  void publicKeyLineHasTypeKeyAndName();
};

void tst_KeyManager::init() { QTest::failOnWarning(); }

void tst_KeyManager::knownPrivateKeyGivesItsKnownPublicKey_data() {
  QTest::addColumn<QString>("privateKey");
  QTest::addColumn<QString>("passphrase");
  QTest::addColumn<QString>("publicLine");
  const auto addRow = [](const char *name, const TestSshKey &key) {
    QTest::newRow(name) << QString(key.privateKey) << QString(key.passphrase)
                        << QString(key.publicLine);
  };
  addRow("ED25519 in PKCS #8", testkeys::ed25519Pem);
  addRow("ED25519 in the OpenSSH format", testkeys::ed25519OpenSsh);
  addRow("ECDSA in SEC 1", testkeys::ecdsaPem);
  addRow("ECDSA in SEC 1 with a passphrase", testkeys::ecdsaPemWithPassphrase);
  addRow("RSA in PKCS #1", testkeys::rsaPem);
}

void tst_KeyManager::knownPrivateKeyGivesItsKnownPublicKey() {
  QFETCH(const QString, privateKey);
  QFETCH(const QString, passphrase);
  QFETCH(const QString, publicLine);

  const auto pair = KeyManager::importKey(u"test"_s, privateKey, passphrase,
                                          thursdayMorning());

  QVERIFY2(pair, errorOf(pair).constData());
  QCOMPARE(publicKeyLine(pair->key), publicLine);
}

void tst_KeyManager::generatedKeyLoadsAgain() {
  const auto generated = KeyManager::generate(u"Laptop"_s, thursdayMorning());
  QVERIFY2(generated, errorOf(generated).constData());

  const auto imported =
      KeyManager::importKey(u"Laptop"_s, generated->privateKey,
                            generated->passphrase, thursdayMorning());

  QVERIFY2(imported, errorOf(imported).constData());
  QCOMPARE(imported->key.type, u"ssh-ed25519"_s);
  QCOMPARE(publicKeyLine(imported->key), publicKeyLine(generated->key));
}

void tst_KeyManager::pemImportWithAWrongPassphraseIsRefused_data() {
  QTest::addColumn<QString>("passphrase");
  QTest::newRow("wrong") << u"wrong passphrase"_s;
  QTest::newRow("none") << QString();
}

void tst_KeyManager::pemImportWithAWrongPassphraseIsRefused() {
  QFETCH(const QString, passphrase);

  const auto pair = KeyManager::importKey(
      u"test"_s, QString(testkeys::ecdsaPemWithPassphrase.privateKey),
      passphrase, thursdayMorning());

  QVERIFY(!pair);
}

void tst_KeyManager::privateKeyIsOnlyInTheSecretStore() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  const AppPaths paths(data.path());
  MemoryStore secrets;
  const TestSshKey &key = testkeys::ecdsaPemWithPassphrase;
  const auto pair =
      KeyManager::importKey(u"Laptop"_s, QString(key.privateKey),
                            QString(key.passphrase), thursdayMorning());
  QVERIFY2(pair, errorOf(pair).constData());

  const auto stored = KeyManager::storeSecrets(secrets, *pair).result();
  QVERIFY2(stored, errorOf(stored).constData());
  const auto added = KeyManager::add(paths, pair->key);
  QVERIFY2(added, errorOf(added).constData());

  const auto loaded = KeyManager::load(paths);
  QVERIFY2(loaded, errorOf(loaded).constData());
  QVERIFY(*loaded == QList<SshKey>{pair->key});
  const QByteArray file =
      contentOf(QDir(data.path()).filePath(AppPaths::keys()));
  const QByteArrayList body = bodyLinesOf(key.privateKey);
  for (const QByteArray &line : body) {
    QVERIFY2(!file.contains(line), line.constData());
  }
  QVERIFY(!file.contains(QByteArray(key.passphrase.latin1())));
  const auto privateKey = secrets.read(privateKeyKey(pair->key.id)).result();
  QCOMPARE(privateKey, QString(key.privateKey));
  const auto passphrase = secrets.read(passphraseKey(pair->key.id)).result();
  QCOMPARE(passphrase, QString(key.passphrase));
}

void tst_KeyManager::removeOfAKeyInUseNamesItsRepositories() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  const AppPaths paths(data.path());
  auto registry = RepositoryRegistry::load(paths, noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  const QUuid key = QUuid::createUuid();
  const auto addRepository = [&registry](const QString &title,
                                         CredentialKind credential,
                                         QUuid sshKey) {
    const auto repository = registry->create(title);
    if (!repository) {
      return false;
    }
    SyncSettings sync;
    sync.credential = credential;
    sync.sshKey = sshKey;
    return registry->setSync(repository->id, sync).has_value();
  };
  QVERIFY(addRepository(u"Work"_s, CredentialKind::Ssh, key));
  QVERIFY(addRepository(u"Home"_s, CredentialKind::Ssh, QUuid::createUuid()));
  QVERIFY(addRepository(u"Old"_s, CredentialKind::Password, key));
  QVERIFY(addRepository(u"Notes"_s, CredentialKind::Ssh, key));

  const auto reloaded = RepositoryRegistry::load(paths, noteFormats());
  QVERIFY2(reloaded, errorOf(reloaded).constData());

  QCOMPARE(KeyManager::usersOf(key, reloaded->repositories()),
           (QStringList{u"Work"_s, u"Notes"_s}));
}

void tst_KeyManager::publicKeyLineHasTypeKeyAndName() {
  const auto pair = KeyManager::generate(u"Work\nlaptop"_s, thursdayMorning());
  QVERIFY2(pair, errorOf(pair).constData());

  const QString line = publicKeyLine(pair->key);

  static const QRegularExpression form(QRegularExpression::anchoredPattern(
      u"ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAI[A-Za-z0-9+/]{43} Work laptop"_s));
  QVERIFY2(form.match(line).hasMatch(), qPrintable(line));
}

QTEST_GUILESS_MAIN(tst_KeyManager)
#include "tst_keymanager.moc"
