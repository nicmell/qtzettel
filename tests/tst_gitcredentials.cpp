#include "apppaths.h"
#include "gitlibrary.h"
#include "gitrepository.h"
#include "gittesting.h"
#include "noteformats.h"
#include "repository.h"
#include "repositoryregistry.h"
#include "secretstore.h"
#include "syncservice.h"
#include "testhelpers.h"
#include "timer.h"

#include <QByteArray>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHostAddress>
#include <QMutex>
#include <QMutexLocker>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <expected>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

constexpr QByteArrayView token = "t0ken-of-the-test";

GitSyncOptions syncOptions() {
  return {.branch = {},
          .message = u"Sync"_s,
          .committer = {.name = u"Tester"_s, .email = u"tester@example.com"_s},
          .now = thursdayMorning()};
}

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

// The files under `folder` whose bytes hold `secret`.
QStringList filesWith(const QString &folder, QByteArrayView secret) {
  QStringList found;
  QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System,
                  QDirIterator::Subdirectories);
  while (it.hasNext()) {
    const QString path = it.next();
    if (contentOf(path).contains(secret)) {
      found.append(path);
    }
  }
  return found;
}

// An HTTP remote on the loopback address that answers each request with 401,
// as a remote does for a revoked token. It runs on a thread of its own,
// because a sync blocks the thread of the test.
class RefusingRemote {
public:
  RefusingRemote() {
    m_server->moveToThread(&m_thread);
    m_thread.start();
    QMetaObject::invokeMethod(
        m_server,
        [this] {
          QObject::connect(m_server, &QTcpServer::newConnection, m_server,
                           [this] { answerNext(); });
          m_port = m_server->listen(QHostAddress::LocalHost)
                       ? m_server->serverPort()
                       : 0;
        },
        Qt::BlockingQueuedConnection);
  }
  ~RefusingRemote() {
    QMetaObject::invokeMethod(
        m_server, [this] { delete m_server; }, Qt::BlockingQueuedConnection);
    m_thread.quit();
    std::ignore = m_thread.wait();
  }
  Q_DISABLE_COPY_MOVE(RefusingRemote)

  [[nodiscard]] bool isListening() const { return m_port != 0; }
  [[nodiscard]] QString url() const {
    return u"http://127.0.0.1:%1/notes.git"_s.arg(m_port);
  }
  // The requests that held an Authorization header.
  [[nodiscard]] int authorizedRequests() const {
    const QMutexLocker locker(&m_mutex);
    return m_authorized;
  }

private:
  void answerNext() {
    QTcpSocket *socket = m_server->nextPendingConnection();
    if (socket == nullptr) {
      return;
    }
    QObject::connect(socket, &QTcpSocket::readyRead, socket,
                     [this, socket] { answer(*socket); });
    QObject::connect(socket, &QTcpSocket::disconnected, socket,
                     &QObject::deleteLater);
  }

  void answer(QTcpSocket &socket) {
    // The request stays in the buffer of the socket until its head ends.
    if (!socket.peek(socket.bytesAvailable()).contains("\r\n\r\n")) {
      return;
    }
    if (socket.readAll().toLower().contains("\r\nauthorization:")) {
      const QMutexLocker locker(&m_mutex);
      ++m_authorized;
    }
    socket.write("HTTP/1.1 401 Unauthorized\r\n"
                 "WWW-Authenticate: Basic realm=\"notes\"\r\n"
                 "Content-Length: 0\r\n"
                 "Connection: close\r\n\r\n");
    socket.disconnectFromHost();
  }

  QThread m_thread;
  QTcpServer *m_server = new QTcpServer;
  quint16 m_port = 0;
  mutable QMutex m_mutex;
  int m_authorized = 0;
};

} // namespace

class tst_GitCredentials : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void tokenIsInNoFileOfTheApp();
  void secondRequestOfOneKindFails();
  void urlWithAPasswordIsRefused_data();
  void urlWithAPasswordIsRefused();

private:
  GitLibrary m_gitLibrary;
  QTemporaryDir m_emptyConfiguration;
};

void tst_GitCredentials::initTestCase() {
  QVERIFY(m_emptyConfiguration.isValid());
  QVERIFY(isolateGitConfiguration(m_emptyConfiguration.path()));
}

void tst_GitCredentials::init() { QTest::failOnWarning(); }

void tst_GitCredentials::tokenIsInNoFileOfTheApp() {
  const RefusingRemote remote;
  QVERIFY(remote.isListening());
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  const auto repository = registry->create(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  SyncSettings settings;
  settings.remoteUrl = remote.url();
  settings.userName = u"me"_s;
  settings.credential = CredentialKind::Password;
  const auto set = registry->setSync(repository->id, settings);
  QVERIFY2(set, errorOf(set).constData());
  MemoryStore secrets;
  const QString key = passwordKey(repository->id);
  QVERIFY(secrets.write(key, QString::fromUtf8(token)).result());
  const QString folder =
      QDir(data.path()).filePath(AppPaths::repository(repository->id));
  QVERIFY(writeFile(folder + u"/a.md"_s, "a"));

  auto git = GitRepository::init(
      folder, {.url = settings.remoteUrl, .branch = settings.branch});
  QVERIFY2(git, errorOf(git).constData());
  ReadyHost host;
  SyncService service({.dataFolder = data.path(),
                       .host = &host,
                       .secrets = &secrets,
                       .clock = thursdayMorning,
                       .timers = makeQtTimer,
                       .progress = {}});
  service.setRepositories(registry->repositories());

  service.request(repository->id, SyncTrigger::Button);

  QTRY_COMPARE(service.state(repository->id), SyncState::Failed);
  QCOMPARE(remote.authorizedRequests(), 1);
  QVERIFY(
      QFile::exists(QDir(data.path()).filePath(AppPaths::log(repository->id))));
  QCOMPARE(filesWith(data.path(), token), QStringList());
}

void tst_GitCredentials::secondRequestOfOneKindFails() {
  const RefusingRemote remote;
  QVERIFY(remote.isListening());
  const QTemporaryDir folder;
  QVERIFY(folder.isValid());
  QVERIFY(writeFile(folder.filePath(u"a.md"_s), "a"));
  auto git =
      GitRepository::init(folder.path(), {.url = remote.url(), .branch = {}});
  QVERIFY2(git, errorOf(git).constData());

  const auto synced = git->sync(
      syncOptions(),
      {.progress = {},
       .cancel = nullptr,
       .login = {.userName = u"me"_s, .password = QString::fromUtf8(token)}});

  QVERIFY(!synced);
  QCOMPARE(remote.authorizedRequests(), 1);
}

void tst_GitCredentials::urlWithAPasswordIsRefused_data() {
  QTest::addColumn<QString>("url");
  const QString secret = QString::fromUtf8(token);
  QTest::newRow("password")
      << u"https://me:"_s + secret + u"@example.com/notes.git"_s;
  QTest::newRow("token as the user")
      << u"https://"_s + secret + u"@github.com/me/notes.git"_s;
  QTest::newRow("plain HTTP to another host")
      << u"http://example.com/"_s + secret + u".git"_s;
}

void tst_GitCredentials::urlWithAPasswordIsRefused() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  const auto repository = registry->create(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QFETCH(const QString, url);
  SyncSettings settings;
  settings.remoteUrl = url;

  QVERIFY(!registry->setSync(repository->id, settings));
  QVERIFY(!GitRepository::init(
      QDir(data.path()).filePath(AppPaths::repository(repository->id)),
      {.url = url, .branch = {}}));

  QCOMPARE(filesWith(data.path(), token), QStringList());
}

QTEST_GUILESS_MAIN(tst_GitCredentials)
#include "tst_gitcredentials.moc"
