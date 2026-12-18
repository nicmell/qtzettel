#include "githubclient.h"
#include "githubtesting.h"
#include "secretstore.h"

#include <QByteArray>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QFuture>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QTimeZone>
#include <QUrl>

#include <expected>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

QString token() { return u"ghp_t0kenOfTheTest"_s; }

// The result of `future`, once it arrives within `timeout`.
template <typename T>
std::optional<T> resultOf(const QFuture<T> &future,
                          QDeadlineTimer timeout = QDeadlineTimer(5000)) {
  if (!QTest::qWaitFor([&future] { return future.isFinished(); }, timeout) ||
      future.resultCount() == 0) {
    return std::nullopt;
  }
  return future.result();
}

QByteArray json(const QJsonObject &object) {
  return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

// Repositories `first` to `first + count - 1`. The even ones are private.
QByteArray repositoryPage(int first, int count) {
  QJsonArray page;
  for (int i = first; i < first + count; ++i) {
    const QString name = u"octo-org/notes-%1"_s.arg(i);
    page.append(QJsonObject{
        {u"full_name"_s, name},
        {u"private"_s, i % 2 == 0},
        {u"clone_url"_s, u"https://github.com/"_s + name + u".git"_s},
        {u"default_branch"_s, u"main"_s}});
  }
  return QJsonDocument(page).toJson(QJsonDocument::Compact);
}

QByteArray pageLink(const GitHubServer &server, int page, const char *rel) {
  return '<' + server.url().toEncoded() +
         "/user/repos?per_page=100&page=" + QByteArray::number(page) +
         ">; rel=\"" + rel + '"';
}

HttpAnswer accountAnswer() {
  return {.status = 200,
          .headers = {},
          .body = json({{u"login"_s, u"octocat"_s},
                        {u"name"_s, u"The Octocat"_s},
                        {u"email"_s, QJsonValue::Null}})};
}

// The messages of the process while it exists.
class LogCapture {
public:
  LogCapture() : m_previous(qInstallMessageHandler(&LogCapture::record)) {}
  ~LogCapture() {
    qInstallMessageHandler(m_previous);
    lines().clear();
  }
  Q_DISABLE_COPY_MOVE(LogCapture)

  static QStringList &lines() {
    static QStringList captured;
    return captured;
  }

private:
  static void record(QtMsgType, const QMessageLogContext &,
                     const QString &message) {
    lines().append(message);
  }

  QtMessageHandler m_previous;
};

} // namespace

class TestGitHubClient : public QObject {
  Q_OBJECT

private Q_SLOTS:
  static void allPagesOfRepositoriesAreListed();
  static void refusedTokenGivesATokenMessage();
  static void spentLimitGivesTheResetTime();
  static void secondaryLimitGivesTheRetryTime_data();
  static void secondaryLimitGivesTheRetryTime();
  static void createWithoutPermissionSaysSo_data();
  static void createWithoutPermissionSaysSo();
  static void existingNameSaysSo();
  static void signOutRemovesTheToken();
  static void tokenDoesNotFollowARedirect();
  static void tokenIsInNoUrlAndNoLog();
  static void pageThatIsNotJsonStoresNoToken();
  static void endlessPagesEnd_data();
  static void endlessPagesEnd();
};

void TestGitHubClient::allPagesOfRepositoriesAreListed() {
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on("GET", "/user/repos?per_page=100",
            {.status = 200,
             .headers = {{"Link", pageLink(server, 2, "next") + ", " +
                                      pageLink(server, 3, "last")}},
             .body = repositoryPage(0, 100)});
  server.on("GET", "/user/repos?per_page=100&page=2",
            {.status = 200,
             .headers = {{"Link", pageLink(server, 3, "next") + ", " +
                                      pageLink(server, 1, "first")}},
             .body = repositoryPage(100, 100)});
  server.on("GET", "/user/repos?per_page=100&page=3",
            {.status = 200,
             .headers = {{"Link", pageLink(server, 2, "prev")}},
             .body = repositoryPage(200, 50)});
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());

  const auto listed = resultOf(client.repositories(token()));

  QVERIFY(listed);
  QVERIFY(listed->has_value());
  const QList<GitHubRepository> &repositories = listed->value();
  QCOMPARE(repositories.size(), 250);
  QCOMPARE(repositories.last().fullName, u"octo-org/notes-249"_s);
  QCOMPARE(repositories.last().cloneUrl,
           u"https://github.com/octo-org/notes-249.git"_s);
  QVERIFY(repositories.first().isPrivate);
  QVERIFY(!repositories.last().isPrivate);
}

void TestGitHubClient::refusedTokenGivesATokenMessage() {
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on("GET", "/user/repos?per_page=100",
            {.status = 401,
             .headers = {},
             .body = R"({"message":"Bad credentials"})"});
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());

  const auto listed = resultOf(client.repositories(token()));

  QVERIFY(listed);
  QVERIFY(!listed->has_value());
  QCOMPARE(listed->error().kind, GitHubError::Kind::Token);
  QVERIFY(!listed->error().message.isEmpty());
}

void TestGitHubClient::spentLimitGivesTheResetTime() {
  constexpr qint64 reset = 1772700000;
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on("GET", "/user",
            {.status = 403,
             .headers = {{"x-ratelimit-limit", "5000"},
                         {"x-ratelimit-remaining", "0"},
                         {"x-ratelimit-reset", QByteArray::number(reset)}},
             .body = R"({"message":"API rate limit exceeded"})"});
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());

  const auto account = resultOf(client.account(token()));

  QVERIFY(account);
  QVERIFY(!account->has_value());
  QCOMPARE(account->error().kind, GitHubError::Kind::Limit);
  QCOMPARE(account->error().resetTime,
           QDateTime::fromSecsSinceEpoch(reset, QTimeZone::UTC));
}

void TestGitHubClient::secondaryLimitGivesTheRetryTime_data() {
  QTest::addColumn<int>("status");
  QTest::newRow("forbidden") << 403;
  QTest::newRow("too many requests") << 429;
}

// The secondary limit of GitHub showed as a token that cannot create
// repositories.
void TestGitHubClient::secondaryLimitGivesTheRetryTime() {
  QFETCH(const int, status);
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on(
      "POST", "/user/repos",
      {.status = status,
       .headers = {{"x-ratelimit-remaining", "4999"}, {"retry-after", "60"}},
       .body = R"({"message":"You have exceeded a secondary rate limit"})"});
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());
  const QDateTime before = QDateTime::currentDateTimeUtc();

  const auto created = resultOf(client.create(token(), u"notes"_s));

  QVERIFY(created);
  QVERIFY(!created->has_value());
  QCOMPARE(created->error().kind, GitHubError::Kind::Limit);
  QCOMPARE_GE(created->error().resetTime, before.addSecs(59));
  QCOMPARE_LE(created->error().resetTime,
              QDateTime::currentDateTimeUtc().addSecs(61));
}

void TestGitHubClient::createWithoutPermissionSaysSo_data() {
  QTest::addColumn<int>("status");
  QTest::newRow("forbidden") << 403;
  QTest::newRow("not found") << 404;
}

void TestGitHubClient::createWithoutPermissionSaysSo() {
  QFETCH(const int, status);
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on("POST", "/user/repos",
            {.status = status,
             .headers = {{"x-ratelimit-remaining", "4999"}},
             .body = R"({"message":"Resource not accessible"})"});
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());

  const auto created = resultOf(client.create(token(), u"notes"_s));

  QVERIFY(created);
  QVERIFY(!created->has_value());
  QCOMPARE(created->error().kind, GitHubError::Kind::Permission);
}

void TestGitHubClient::existingNameSaysSo() {
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on("POST", "/user/repos",
            {.status = 422,
             .headers = {},
             .body = R"({"message":"Repository creation failed.",)"
                     R"("errors":[{"resource":"Repository","code":"custom",)"
                     R"("field":"name",)"
                     R"("message":"name already exists on this account"}]})"});
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());

  const auto created = resultOf(client.create(token(), u"notes"_s));

  QVERIFY(created);
  QVERIFY(!created->has_value());
  QCOMPARE(created->error().kind, GitHubError::Kind::NameTaken);
  QCOMPARE(server.requests().size(), 1);
  const QJsonObject body =
      QJsonDocument::fromJson(server.requests().first().body).object();
  QCOMPARE(body.value(u"name"_s).toString(), u"notes"_s);
  QVERIFY(body.value(u"private"_s).toBool());
}

void TestGitHubClient::signOutRemovesTheToken() {
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on("GET", "/user", accountAnswer());
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());
  MemoryStore store;
  const auto signedIn = resultOf(signInToGitHub(client, store, token()));
  QVERIFY(signedIn);
  QVERIFY(signedIn->has_value());
  QCOMPARE(signedIn->value().login, u"octocat"_s);
  const std::expected<QString, QString> stored = token();
  QCOMPARE(resultOf(store.read(gitHubTokenKey())), stored);

  const auto signedOut = resultOf(signOutOfGitHub(store));

  QVERIFY(signedOut);
  QVERIFY(signedOut->has_value());
  const std::expected<QString, QString> none = QString();
  QCOMPARE(resultOf(store.read(gitHubTokenKey())), none);
}

void TestGitHubClient::tokenDoesNotFollowARedirect() {
  GitHubServer server;
  GitHubServer otherHost;
  QVERIFY(server.isListening());
  QVERIFY(otherHost.isListening());
  otherHost.on("GET", "/user", accountAnswer());
  server.on("GET", "/user",
            {.status = 302,
             .headers = {{"Location", otherHost.url().toEncoded() + "/user"}},
             .body = {}});
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());

  const auto account = resultOf(client.account(token()));

  QVERIFY(account);
  QVERIFY(!account->has_value());
  QCOMPARE(server.requests().size(), 1);
  QVERIFY(otherHost.requests().isEmpty());
}

void TestGitHubClient::tokenIsInNoUrlAndNoLog() {
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on("GET", "/user", accountAnswer());
  server.on("GET", "/user/repos?per_page=100",
            {.status = 200,
             .headers = {{"Link", pageLink(server, 2, "next")}},
             .body = repositoryPage(0, 100)});
  server.on("GET", "/user/repos?per_page=100&page=2",
            {.status = 401, .headers = {}, .body = "{}"});
  server.on("POST", "/user/repos", {.status = 500, .headers = {}, .body = {}});
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());
  const LogCapture log;

  QVERIFY(resultOf(client.account(token())));
  QVERIFY(resultOf(client.repositories(token())));
  QVERIFY(resultOf(client.create(token(), u"notes"_s)));

  QCOMPARE(server.requests().size(), 4);
  for (const HttpRequest &request : server.requests()) {
    QCOMPARE(headerOf(request, "authorization"), "Bearer " + token().toUtf8());
    QVERIFY2(!request.target.contains(token().toUtf8()),
             request.target.constData());
  }
  for (const QString &line : std::as_const(LogCapture::lines())) {
    QVERIFY2(!line.contains(token()), qPrintable(line));
  }
}

void TestGitHubClient::pageThatIsNotJsonStoresNoToken() {
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on("GET", "/user",
            {.status = 200,
             .headers = {{"Content-Type", "text/html"}},
             .body = "<html><body>Sign in to the network</body></html>"});
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());
  MemoryStore store;

  const auto signedIn = resultOf(signInToGitHub(client, store, token()));

  QVERIFY(signedIn);
  QVERIFY(!signedIn->has_value());
  const std::expected<QString, QString> none = QString();
  QCOMPARE(resultOf(store.read(gitHubTokenKey())), none);
}

void TestGitHubClient::endlessPagesEnd_data() {
  QTest::addColumn<int>("pages");
  QTest::newRow("a page that links to itself") << 1;
  QTest::newRow("a ring of 150 pages") << 150;
}

void TestGitHubClient::endlessPagesEnd() {
  QFETCH(const int, pages);
  GitHubServer server;
  QVERIFY(server.isListening());
  const auto target = [](int page) -> QByteArray {
    return page == 1
               ? "/user/repos?per_page=100"
               : "/user/repos?per_page=100&page=" + QByteArray::number(page);
  };
  for (int page = 1; page <= pages; ++page) {
    const int next = page == pages ? 1 : page + 1;
    server.on("GET", target(page),
              {.status = 200,
               .headers = {{"Link", '<' + server.url().toEncoded() +
                                        target(next) + ">; rel=\"next\""}},
               .body = repositoryPage(page, 1)});
  }
  QNetworkAccessManager network;
  const GitHubClient client(&network, server.url());

  // A request to the local server takes about 45 ms.
  const auto listed =
      resultOf(client.repositories(token()), QDeadlineTimer(30'000));

  QVERIFY(listed);
  QVERIFY(server.requests().size() <= 100);
}

QTEST_GUILESS_MAIN(TestGitHubClient)
#include "tst_githubclient.moc"
