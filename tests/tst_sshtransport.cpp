#include "apppaths.h"
#include "gitlibrary.h"
#include "gitrepository.h"
#include "gittesting.h"
#include "keymanager.h"
#include "knownhosts.h"
#include "noteformats.h"
#include "remoteurl.h"
#include "repository.h"
#include "repositoryregistry.h"
#include "secretstore.h"
#include "sshkeys.h"
#include "syncservice.h"
#include "testhelpers.h"
#include "timer.h"

#include <QByteArray>
#include <QByteArrayList>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QObject>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

#include <git2/common.h>

#include <expected>
#include <memory>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

constexpr auto sshd = "/usr/sbin/sshd";
constexpr int serverStartMs = 10'000;
constexpr int serverLogMs = 200;

GitSyncOptions syncOptions() {
  return {.branch = {},
          .message = u"Sync"_s,
          .committer = {.name = u"Tester"_s, .email = u"tester@example.com"_s},
          .now = thursdayMorning()};
}

std::expected<void, QString> trustEachHost(const HostKey &) { return {}; }

// A host with no editor to save.
class ReadyHost final : public SyncHost {
public:
  ReadyHost() = default;
  ~ReadyHost() override = default;
  Q_DISABLE_COPY_MOVE(ReadyHost)

  QFuture<void> beforeSync(QUuid) override {
    return QtFuture::makeReadyVoidFuture();
  }
  void afterSync(QUuid, const QStringList &) override {}
};

// libgit2 reads the known hosts of `folder`/.ssh.
bool setGitHome(const QString &folder) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
  return git_libgit2_opts(GIT_OPT_SET_HOMEDIR,
                          QFile::encodeName(folder).constData()) == 0;
}

bool writeKnownHosts(const QString &path, QByteArrayView bytes) {
  return QDir().mkpath(QFileInfo(path).absolutePath()) &&
         writeFile(path, bytes);
}

// A free port of the loopback address, which another program can take first.
quint16 freePort() {
  QTcpServer server;
  return server.listen(QHostAddress::LocalHost) ? server.serverPort() : 0;
}

// An sshd of the current user on a free port of 127.0.0.1, with a host key of
// its own, which accepts the keys of `authorizedLines` and runs the Git tools
// of the PATH of the test. It stops at its end.
class SshServer {
public:
  explicit SshServer(const QStringList &authorizedLines) : m_port(freePort()) {
    const QString git = QStandardPaths::findExecutable(u"git"_s);
    if (!m_folder.isValid() || m_port == 0 || git.isEmpty() ||
        !writeFile(m_folder.filePath(u"authorized_keys"_s),
                   (authorizedLines.join(u'\n') + u'\n').toUtf8()) ||
        !makeHostKey(u"ed25519"_s) || !makeHostKey(u"ecdsa"_s)) {
      return;
    }
    const QString configuration =
        u"Port %1\nListenAddress 127.0.0.1\nHostKey %2_ed25519\n"
        "HostKey %2_ecdsa\nAuthorizedKeysFile %3\nPidFile %4\nStrictModes "
        "no\nUsePAM no\n"
        "PasswordAuthentication no\nKbdInteractiveAuthentication no\n"
        "PubkeyAuthentication yes\nLogLevel VERBOSE\n"
        "SetEnv PATH=%5:/usr/bin:/bin\n"_s.arg(
            QString::number(m_port), m_folder.filePath(u"host"_s),
            m_folder.filePath(u"authorized_keys"_s),
            m_folder.filePath(u"sshd.pid"_s), QFileInfo(git).absolutePath());
    if (!writeFile(m_folder.filePath(u"sshd_config"_s),
                   configuration.toUtf8())) {
      return;
    }
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    m_process.start(
        QString::fromLatin1(sshd),
        {u"-D"_s, u"-e"_s, u"-f"_s, m_folder.filePath(u"sshd_config"_s)});
    const QDeadlineTimer deadline(serverStartMs);
    while (!m_output.contains("Server listening") && !deadline.hasExpired() &&
           m_process.waitForReadyRead(
               static_cast<int>(deadline.remainingTime()))) {
      m_output += m_process.readAll();
    }
    m_running = m_output.contains("Server listening");
  }
  ~SshServer() {
    m_process.terminate();
    std::ignore = m_process.waitForFinished();
  }
  Q_DISABLE_COPY_MOVE(SshServer)

  [[nodiscard]] bool isRunning() const { return m_running; }
  // What the server wrote before it listened.
  [[nodiscard]] QByteArray output() const { return m_output; }
  // The log of the server since the last call.
  QByteArray takeLog() {
    QByteArray log = m_process.readAll();
    while (m_process.waitForReadyRead(serverLogMs)) {
      log += m_process.readAll();
    }
    return log;
  }
  [[nodiscard]] QString url(const QString &path) const {
    return u"ssh://%1@127.0.0.1:%2%3"_s.arg(qEnvironmentVariable("USER"),
                                            QString::number(m_port), path);
  }
  [[nodiscard]] QString knownHost() const {
    return u"[127.0.0.1]:%1"_s.arg(m_port);
  }
  // The line of the known hosts for the host key of `type`, ed25519 or ecdsa.
  [[nodiscard]] QByteArray knownHostLine(const QString &type) const {
    const QByteArrayList fields =
        contentOf(m_folder.filePath(u"host_%1.pub"_s.arg(type))).split(' ');
    return fields.size() < 2 ? QByteArray()
                             : knownHost().toUtf8() + ' ' + fields.at(0) + ' ' +
                                   fields.at(1) + '\n';
  }

private:
  bool makeHostKey(const QString &type) {
    return QProcess::execute(u"ssh-keygen"_s,
                             {u"-q"_s, u"-t"_s, type, u"-N"_s, QString(),
                              u"-f"_s, m_folder.filePath(u"host_"_s + type)}) ==
           0;
  }

  QTemporaryDir m_folder;
  QProcess m_process;
  quint16 m_port;
  QByteArray m_output;
  bool m_running = false;
};

// A repository of a data folder of the test that syncs over SSH with `key`,
// and its sync service. Each question about a host key gets `trust`.
class SshSync {
public:
  SshSync(const QString &url, const TestSshKey &key, bool trust = true)
      : m_service({.dataFolder = m_data.path(),
                   .host = &m_host,
                   .secrets = &m_secrets,
                   .clock = thursdayMorning,
                   .timers = makeQtTimer,
                   .progress = {}}) {
    QObject::connect(&m_service, &SyncService::hostKeyAsked, &m_service,
                     [this, trust] {
                       if (const auto question = m_service.hostKeyQuestion()) {
                         m_questions.append(*question);
                         m_service.answerHostKey(trust);
                       }
                     });
    m_error = prepare(url, key);
  }

  [[nodiscard]] QString error() const { return m_error; }
  [[nodiscard]] QString knownHostsPath() const {
    return QDir(m_data.path()).filePath(AppPaths::knownHosts());
  }
  [[nodiscard]] const QList<HostKey> &questions() const { return m_questions; }
  [[nodiscard]] SyncState state() const { return m_service.state(m_id); }
  [[nodiscard]] QString syncError() const { return m_service.error(m_id); }
  [[nodiscard]] QString repositoryPath() const {
    return QDir(m_data.path()).filePath(AppPaths::repository(m_id));
  }

  void sync() { m_service.request(m_id, SyncTrigger::Button); }

private:
  QString prepare(const QString &url, const TestSshKey &key) {
    if (!m_data.isValid()) {
      return u"No data folder"_s;
    }
    auto registry =
        RepositoryRegistry::load(AppPaths(m_data.path()), noteFormats());
    if (!registry) {
      return registry.error();
    }
    const auto pair =
        KeyManager::importKey(u"test"_s, QString(key.privateKey),
                              QString(key.passphrase), thursdayMorning());
    if (!pair) {
      return pair.error();
    }
    const auto repository = registry->create(u"Notes"_s);
    if (!repository) {
      return repository.error();
    }
    m_id = repository->id;
    SyncSettings settings;
    settings.remoteUrl = url;
    settings.credential = CredentialKind::Ssh;
    settings.sshKey = pair->key.id;
    if (const auto set = registry->setSync(m_id, settings); !set) {
      return set.error();
    }
    if (const auto stored = KeyManager::storeSecrets(m_secrets, *pair).result();
        !stored) {
      return stored.error();
    }
    const auto git = GitRepository::init(
        QDir(m_data.path()).filePath(AppPaths::repository(m_id)),
        {.url = url, .branch = {}});
    if (!git) {
      return git.error();
    }
    m_service.setRepositories(registry->repositories());
    return {};
  }

  QTemporaryDir m_data;
  ReadyHost m_host;
  MemoryStore m_secrets;
  SyncService m_service;
  QUuid m_id;
  QList<HostKey> m_questions;
  QString m_error;
};

} // namespace

class tst_SshTransport : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void scpLikeUrlIsAnSshUrl_data();
  void scpLikeUrlIsAnSshUrl();
  void cloneOverSshWorksForEachKeyType_data();
  void cloneOverSshWorksForEachKeyType();
  void refusedKeyIsTriedOnce();
  void unknownHostAsksTheUser();
  void trustedHostIsNotAskedAgain();
  void changedHostKeyStopsTheSync();
  void knownHostsOfTheUserAreIgnored();
  void keyOfANewTypeForAKnownHostAsksTheUser();
  void cancelledCloneWithdrawsItsQuestion();
  void hostNameCaseIsTheSameHost();
  void refusedPushShowsTheTextOfTheServer();

private:
  // The SSH URL of the remote, or a skip with no sshd.
  [[nodiscard]] std::optional<QString> remoteUrl() const;

  GitLibrary m_gitLibrary;
  QTemporaryDir m_emptyFolder;
  QTemporaryDir m_remoteFolder;
  std::optional<SshKeyPair> m_generated;
  std::unique_ptr<SshServer> m_server;
};

void tst_SshTransport::initTestCase() {
  QVERIFY(m_emptyFolder.isValid());
  QVERIFY(m_remoteFolder.isValid());
  QVERIFY(isolateGitConfiguration(m_emptyFolder.path()));
  const auto generated = KeyManager::generate(u"test"_s, thursdayMorning());
  QVERIFY2(generated, errorOf(generated).constData());
  m_generated = *generated;
  if (!QFile::exists(QString::fromLatin1(sshd))) {
    return;
  }
  const QString remote = m_remoteFolder.filePath(u"remote.git"_s);
  const QString seed = m_remoteFolder.filePath(u"seed"_s);
  QVERIFY(makeBareRemote(remote));
  QVERIFY(QDir().mkpath(seed));
  QVERIFY(writeFile(seed + u"/a.md"_s, "a\n"));
  auto git = GitRepository::init(seed, {.url = remote, .branch = u"main"_s});
  QVERIFY2(git, errorOf(git).constData());
  const auto synced = git->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  m_server = std::make_unique<SshServer>(QStringList{
      QString(testkeys::ed25519Pem.publicLine),
      QString(testkeys::ecdsaPem.publicLine),
      QString(testkeys::ecdsaPemWithPassphrase.publicLine),
      QString(testkeys::rsaPem.publicLine),
      QString(testkeys::ecdsaOpenSsh.publicLine),
      QString(testkeys::rsaOpenSsh.publicLine),
      QString(testkeys::ed25519OpenSshWithPassphrase.publicLine),
      publicKeyLine(m_generated->key),
  });
  QVERIFY2(m_server->isRunning(), m_server->output().constData());
}

void tst_SshTransport::init() {
  QTest::failOnWarning();
  QVERIFY(setGitHome(m_emptyFolder.path()));
}

std::optional<QString> tst_SshTransport::remoteUrl() const {
  if (!m_server) {
    return std::nullopt;
  }
  return m_server->url(m_remoteFolder.filePath(u"remote.git"_s));
}

void tst_SshTransport::scpLikeUrlIsAnSshUrl_data() {
  QTest::addColumn<QString>("url");
  QTest::addColumn<QString>("knownHost");
  QTest::newRow("scp with a path from the root")
      << u"git@host:/srv/notes.git"_s << u"host"_s;
  QTest::newRow("scp with a path from the home")
      << u"git@github.com:me/notes.git"_s << u"github.com"_s;
  QTest::newRow("ssh") << u"ssh://git@host/srv/notes.git"_s << u"host"_s;
  QTest::newRow("ssh with a port")
      << u"ssh://git@host:2222/srv/notes.git"_s << u"[host]:2222"_s;
}

void tst_SshTransport::scpLikeUrlIsAnSshUrl() {
  QFETCH(const QString, url);
  QFETCH(const QString, knownHost);

  const auto parsed = RemoteUrl::parse(url);

  QVERIFY2(parsed, errorOf(parsed).constData());
  QCOMPARE(parsed->kind(), RemoteUrl::Kind::Ssh);
  QCOMPARE(parsed->knownHost(), knownHost);
}

void tst_SshTransport::cloneOverSshWorksForEachKeyType_data() {
  QTest::addColumn<QString>("privateKey");
  QTest::addColumn<QString>("passphrase");
  const auto addRow = [](const char *name, const TestSshKey &key) {
    QTest::newRow(name) << QString(key.privateKey) << QString(key.passphrase);
  };
  QTest::newRow("ED25519 that the app generates")
      << m_generated->privateKey << m_generated->passphrase;
  addRow("ED25519 in PKCS #8", testkeys::ed25519Pem);
  addRow("ED25519 in the OpenSSH format", testkeys::ed25519OpenSsh);
  addRow("ED25519 in the OpenSSH format with a passphrase",
         testkeys::ed25519OpenSshWithPassphrase);
  addRow("ECDSA in SEC 1", testkeys::ecdsaPem);
  addRow("ECDSA in SEC 1 with a passphrase", testkeys::ecdsaPemWithPassphrase);
  addRow("ECDSA in the OpenSSH format", testkeys::ecdsaOpenSsh);
  addRow("RSA in PKCS #1", testkeys::rsaPem);
  addRow("RSA in the OpenSSH format", testkeys::rsaOpenSsh);
}

void tst_SshTransport::cloneOverSshWorksForEachKeyType() {
  const auto url = remoteUrl();
  if (!url) {
    QSKIP("No sshd");
  }
  QFETCH(const QString, privateKey);
  QFETCH(const QString, passphrase);
  const auto pair = KeyManager::importKey(u"test"_s, privateKey, passphrase,
                                          thursdayMorning());
  QVERIFY2(pair, errorOf(pair).constData());
  const QTemporaryDir folder;
  QVERIFY(folder.isValid());

  const auto cloned = GitRepository::clone(
      {.url = *url, .branch = {}}, folder.filePath(u"clone"_s),
      {.progress = {},
       .cancel = nullptr,
       .login = {.userName = {},
                 .password = {},
                 .privateKey = pair->privateKey,
                 .passphrase = pair->passphrase},
       .hostKey = trustEachHost});

  QVERIFY2(cloned, errorOf(cloned).constData());
  QVERIFY(QFile::exists(folder.filePath(u"clone/a.md"_s)));
}

// A wrong passphrase fails in libssh2 before any try at the server, so only a
// refused key makes libgit2 ask again.
void tst_SshTransport::refusedKeyIsTriedOnce() {
  const auto url = remoteUrl();
  if (!url) {
    QSKIP("No sshd");
  }
  const auto unknown = KeyManager::generate(u"test"_s, thursdayMorning());
  QVERIFY2(unknown, errorOf(unknown).constData());
  const QTemporaryDir folder;
  QVERIFY(folder.isValid());
  std::ignore = m_server->takeLog();

  const auto cloned = GitRepository::clone(
      {.url = *url, .branch = {}}, folder.filePath(u"clone"_s),
      {.progress = {},
       .cancel = nullptr,
       .login = {.userName = {},
                 .password = {},
                 .privateKey = unknown->privateKey,
                 .passphrase = {}},
       .hostKey = trustEachHost});

  QVERIFY(!cloned);
  QVERIFY(!QFile::exists(folder.filePath(u"clone"_s)));
  // sshd ends a loop of libgit2 only after MaxAuthTries.
  const QByteArray log = m_server->takeLog();
  QVERIFY2(log.count("Failed publickey") <= 1, log.constData());
}

void tst_SshTransport::unknownHostAsksTheUser() {
  const auto url = remoteUrl();
  if (!url) {
    QSKIP("No sshd");
  }
  SshSync sync(*url, testkeys::ed25519Pem);
  QVERIFY2(sync.error().isEmpty(), qPrintable(sync.error()));

  sync.sync();

  QTRY_COMPARE(sync.state(), SyncState::Idle);
  QVERIFY2(sync.syncError().isEmpty(), qPrintable(sync.syncError()));
  QCOMPARE(sync.questions().size(), 1);
  QCOMPARE(sync.questions().constFirst().host, m_server->knownHost());
  QVERIFY(contentOf(sync.knownHostsPath())
              .startsWith(m_server->knownHost().toUtf8() + ' ' +
                          sync.questions().constFirst().type.toLatin1() + ' '));
}

void tst_SshTransport::trustedHostIsNotAskedAgain() {
  const auto url = remoteUrl();
  if (!url) {
    QSKIP("No sshd");
  }
  SshSync sync(*url, testkeys::ed25519Pem);
  QVERIFY2(sync.error().isEmpty(), qPrintable(sync.error()));
  sync.sync();
  QTRY_COMPARE(sync.state(), SyncState::Idle);
  QCOMPARE(sync.questions().size(), 1);

  sync.sync();

  QTRY_COMPARE(sync.state(), SyncState::Idle);
  QVERIFY2(sync.syncError().isEmpty(), qPrintable(sync.syncError()));
  QCOMPARE(sync.questions().size(), 1);
}

void tst_SshTransport::changedHostKeyStopsTheSync() {
  const auto url = remoteUrl();
  if (!url) {
    QSKIP("No sshd");
  }
  SshSync sync(*url, testkeys::ed25519Pem);
  QVERIFY2(sync.error().isEmpty(), qPrintable(sync.error()));
  // The key of another server.
  const QByteArray known =
      m_server->knownHost().toUtf8() + ' ' +
      QByteArray(testkeys::ed25519OpenSsh.publicLine.latin1())
          .chopped(QByteArrayView(" test").size()) +
      '\n';
  QVERIFY(writeKnownHosts(sync.knownHostsPath(), known));

  sync.sync();

  QTRY_COMPARE(sync.state(), SyncState::Failed);
  QCOMPARE(sync.questions().size(), 0);
  QCOMPARE(contentOf(sync.knownHostsPath()), known);
}

void tst_SshTransport::knownHostsOfTheUserAreIgnored() {
  const auto url = remoteUrl();
  if (!url) {
    QSKIP("No sshd");
  }
  // A known hosts file of the user that names only the ECDSA key of the
  // server, so libgit2 asks the server for that type if it reads the file.
  const QTemporaryDir home;
  QVERIFY(home.isValid());
  QVERIFY(writeKnownHosts(home.filePath(u".ssh/known_hosts"_s),
                          m_server->knownHostLine(u"ecdsa"_s)));
  QVERIFY(setGitHome(home.path()));
  SshSync sync(*url, testkeys::ed25519Pem);
  QVERIFY2(sync.error().isEmpty(), qPrintable(sync.error()));
  QVERIFY(writeKnownHosts(sync.knownHostsPath(),
                          m_server->knownHostLine(u"ed25519"_s)));

  sync.sync();

  QTRY_VERIFY(sync.state() == SyncState::Idle ||
              sync.state() == SyncState::Failed);
  QVERIFY2(sync.syncError().isEmpty(), qPrintable(sync.syncError()));
  QCOMPARE(sync.state(), SyncState::Idle);
  QCOMPARE(sync.questions().size(), 0);
}

void tst_SshTransport::keyOfANewTypeForAKnownHostAsksTheUser() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  const QString path = QDir(data.path()).filePath(AppPaths::knownHosts());
  const QByteArray ecdsaLine =
      "host " +
      QByteArray(testkeys::ecdsaPem.publicLine.latin1())
          .chopped(QByteArrayView(" test").size()) +
      '\n';
  QVERIFY(writeKnownHosts(path, ecdsaLine));
  const QList<QByteArray> ed25519 =
      QByteArray(testkeys::ed25519OpenSsh.publicLine.latin1()).split(' ');
  int questions = 0;

  const auto checked =
      KnownHosts(AppPaths(data.path()))
          .check(hostKeyOf(u"host"_s, QByteArray::fromBase64(ed25519.at(1))),
                 [&questions](const HostKey &) {
                   ++questions;
                   return true;
                 });

  QVERIFY2(checked, errorOf(checked).constData());
  QCOMPARE(questions, 1);
  QVERIFY(contentOf(path).startsWith(ecdsaLine + "host ssh-ed25519 "));
}

void tst_SshTransport::cancelledCloneWithdrawsItsQuestion() {
  const auto url = remoteUrl();
  if (!url) {
    QSKIP("No sshd");
  }
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  ReadyHost host;
  MemoryStore secrets;
  SyncService service({.dataFolder = data.path(),
                       .host = &host,
                       .secrets = &secrets,
                       .clock = thursdayMorning,
                       .timers = makeQtTimer,
                       .progress = {}});
  const QUuid repository = QUuid::createUuid();
  QFuture<std::expected<void, QString>> cloned =
      service.clone(repository, {.url = *url, .branch = {}},
                    {.userName = {},
                     .password = {},
                     .privateKey = QString(testkeys::ed25519Pem.privateKey),
                     .passphrase = {}});
  QTRY_VERIFY(service.hostKeyQuestion().has_value());

  service.cancelClone(repository);

  QTRY_VERIFY(cloned.isFinished());
  QTRY_VERIFY(!service.hostKeyQuestion().has_value());
}

void tst_SshTransport::hostNameCaseIsTheSameHost() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  const QString path = QDir(data.path()).filePath(AppPaths::knownHosts());
  const QList<QByteArray> line =
      QByteArray(testkeys::ed25519OpenSsh.publicLine.latin1()).split(' ');
  QVERIFY(writeKnownHosts(path, "github.com " + line.at(0) + ' ' + line.at(1) +
                                    '\n'));
  int questions = 0;

  const auto checked =
      KnownHosts(AppPaths(data.path()))
          .check(hostKeyOf(u"GitHub.com"_s, QByteArray::fromBase64(line.at(1))),
                 [&questions](const HostKey &) {
                   ++questions;
                   return true;
                 });

  QVERIFY2(checked, errorOf(checked).constData());
  QCOMPARE(questions, 0);
}

// libgit2 runs no hook for a remote that is a folder, so the remote is behind
// the sshd.
void tst_SshTransport::refusedPushShowsTheTextOfTheServer() {
  if (!m_server) {
    QSKIP("No sshd");
  }
  const QTemporaryDir remoteFolder;
  QVERIFY(remoteFolder.isValid());
  const QString remote = remoteFolder.filePath(u"declined.git"_s);
  const QString hook = remote + u"/hooks/pre-receive"_s;
  const QString runs = remoteFolder.filePath(u"runs"_s);
  QVERIFY(makeBareRemote(remote));
  // 6.6 KB of progress come before the text of the hook, and its line ends
  // in a carriage return and a line feed.
  QVERIFY(writeFile(hook, "#!/bin/sh\necho run >> '" + runs.toUtf8() +
                              "'\ni=0\n"
                              "while [ $i -lt 200 ]; do\n"
                              "  printf 'Resolving deltas: %d%% (%d/200)\\r' "
                              "$((i / 2)) $i >&2\n"
                              "  i=$((i + 1))\n"
                              "done\n"
                              "printf 'error: File big.bin is 120.00 MB; "
                              "this exceeds the file size limit\\r\\n' >&2\n"
                              "exit 1\n"));
  QVERIFY(QFile::setPermissions(hook, QFile::ReadOwner | QFile::WriteOwner |
                                          QFile::ExeOwner));
  SshSync sync(m_server->url(remote), testkeys::ed25519Pem);
  QVERIFY2(sync.error().isEmpty(), qPrintable(sync.error()));
  QVERIFY(writeFile(sync.repositoryPath() + u"/big.bin"_s, "big"));

  sync.sync();

  QTRY_COMPARE(sync.state(), SyncState::Failed);
  QVERIFY2(sync.syncError().contains(
               u"error: File big.bin is 120.00 MB; this exceeds the file "
               "size limit"_s),
           qPrintable(sync.syncError()));
  QCOMPARE(contentOf(runs), "run\n");
}

QTEST_GUILESS_MAIN(tst_SshTransport)
#include "tst_sshtransport.moc"
