#include "githubclient.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QObject>
#include <QPromise>
#include <QSet>
#include <QTimeZone>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

using Kind = GitHubError::Kind;

// One answer of GitHub.
struct Answer {
  // 0: no answer arrived.
  int status = 0;
  QByteArray body;
  QByteArray remainingRequests;
  QByteArray resetTime;
  // Seconds, with the secondary limit.
  QByteArray retryAfter;
  QByteArray link;
};

// The HTTP status codes of the answers of GitHub.
namespace status {
constexpr int ok = 200;
constexpr int created = 201;
constexpr int unauthorized = 401;
constexpr int forbidden = 403;
constexpr int notFound = 404;
constexpr int unprocessable = 422;
constexpr int tooManyRequests = 429;
} // namespace status

enum class Call {
  Read,
  Create,
};

QNetworkRequest requestFor(const QUrl &url, const QString &token) {
  QNetworkRequest request(url);
  request.setRawHeader("Accept"_ba, "application/vnd.github+json"_ba);
  request.setRawHeader("Authorization"_ba, "Bearer "_ba + token.toUtf8());
  request.setRawHeader("X-GitHub-Api-Version"_ba, "2026-03-10"_ba);
  request.setHeader(QNetworkRequest::UserAgentHeader, u"QtZettel"_s);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::SameOriginRedirectPolicy);
  request.setTransferTimeout();
  return request;
}

QUrl urlOf(const QUrl &base, const QString &path) {
  QUrl url = base;
  url.setPath(base.path() + path);
  return url;
}

bool sameOrigin(const QUrl &url, const QUrl &base) {
  return url.scheme() == base.scheme() && url.host() == base.host() &&
         url.port() == base.port();
}

// Gives the answer to `reply` to `handle`, on the thread of the call.
void onAnswer(QNetworkReply *reply,
              const std::function<void(const Answer &)> &handle) {
  QObject::connect(reply, &QNetworkReply::finished, reply, [reply, handle] {
    reply->deleteLater();
    handle(
        {.status =
             reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
         .body = reply->readAll(),
         .remainingRequests = reply->rawHeader("x-ratelimit-remaining"_ba),
         .resetTime = reply->rawHeader("x-ratelimit-reset"_ba),
         .retryAfter = reply->rawHeader("retry-after"_ba),
         .link = reply->rawHeader("link"_ba)});
  });
}

GitHubError errorOf(Kind kind, QString message) {
  return {.kind = kind, .message = std::move(message), .resetTime = {}};
}

std::optional<GitHubError> callError(int status, Call call) {
  if (call == Call::Create &&
      (status == status::forbidden || status == status::notFound)) {
    return errorOf(Kind::Permission,
                   GitHubClient::tr("The token cannot create repositories"));
  }
  if (call == Call::Create && status == status::unprocessable) {
    return errorOf(Kind::NameTaken,
                   GitHubClient::tr("A repository with this name exists"));
  }
  return std::nullopt;
}

// The error of `answer`, which succeeds with `success`.
std::optional<GitHubError> failureOf(const Answer &answer, int success,
                                     Call call) {
  if (answer.status == 0) {
    return errorOf(Kind::Unreachable,
                   GitHubClient::tr("GitHub is not reachable"));
  }
  if (answer.status == success) {
    return std::nullopt;
  }
  if (answer.status == status::unauthorized) {
    return errorOf(Kind::Token, GitHubClient::tr("GitHub refused the token"));
  }
  const bool spent = answer.remainingRequests == "0";
  if ((answer.status == status::forbidden ||
       answer.status == status::tooManyRequests) &&
      (spent || !answer.retryAfter.isEmpty())) {
    const QDateTime reset =
        spent ? QDateTime::fromSecsSinceEpoch(answer.resetTime.toLongLong(),
                                              QTimeZone::UTC)
              : QDateTime::currentDateTimeUtc().addSecs(
                    answer.retryAfter.toLongLong());
    return GitHubError{
        .kind = Kind::Limit,
        .message =
            GitHubClient::tr("The request limit of GitHub is reached until %1")
                .arg(QLocale().toString(reset.toLocalTime(),
                                        QLocale::ShortFormat)),
        .resetTime = reset};
  }
  if (auto error = callError(answer.status, call)) {
    return error;
  }
  return errorOf(Kind::Other, GitHubClient::tr("GitHub answered with code %1")
                                  .arg(QString::number(answer.status)));
}

GitHubError unreadable() {
  return errorOf(Kind::Other,
                 GitHubClient::tr("GitHub gave an answer that is not JSON of "
                                  "the API"));
}

std::expected<QJsonDocument, GitHubError> documentOf(const QByteArray &body) {
  QJsonParseError error{};
  QJsonDocument document = QJsonDocument::fromJson(body, &error);
  if (error.error != QJsonParseError::NoError) {
    return std::unexpected(unreadable());
  }
  return document;
}

std::expected<GitHubRepository, GitHubError>
repositoryOf(const QJsonValue &value) {
  const QJsonObject object = value.toObject();
  GitHubRepository repository{
      .fullName = object.value(u"full_name"_s).toString(),
      .isPrivate = object.value(u"private"_s).toBool(),
      .cloneUrl = object.value(u"clone_url"_s).toString(),
      .defaultBranch = object.value(u"default_branch"_s).toString()};
  if (repository.fullName.isEmpty() || repository.cloneUrl.isEmpty()) {
    return std::unexpected(unreadable());
  }
  return repository;
}

std::expected<GitHubAccount, GitHubError> accountOf(const QByteArray &body) {
  return documentOf(body).and_then(
      [](const QJsonDocument &document)
          -> std::expected<GitHubAccount, GitHubError> {
        const QJsonObject object = document.object();
        GitHubAccount account{.login = object.value(u"login"_s).toString(),
                              .name = object.value(u"name"_s).toString(),
                              .email = object.value(u"email"_s).toString()};
        if (account.login.isEmpty()) {
          return std::unexpected(unreadable());
        }
        return account;
      });
}

std::expected<GitHubRepository, GitHubError> createdOf(const QByteArray &body) {
  return documentOf(body).and_then([](const QJsonDocument &document) {
    return repositoryOf(document.object());
  });
}

std::expected<QList<GitHubRepository>, GitHubError>
pageOf(const QByteArray &body) {
  const auto document = documentOf(body);
  if (!document || !document->isArray()) {
    return std::unexpected(unreadable());
  }
  QList<GitHubRepository> page;
  const QJsonArray values = document->array();
  const bool readable =
      std::ranges::all_of(values, [&page](const QJsonValue &value) {
        auto repository = repositoryOf(value);
        if (!repository) {
          return false;
        }
        page.append(*std::move(repository));
        return true;
      });
  if (!readable) {
    return std::unexpected(unreadable());
  }
  return page;
}

// The URL of the part of a Link header with rel="next", or an empty URL.
QUrl nextPage(const QByteArray &link) {
  const QList<QByteArray> parts = link.split(',');
  for (const QByteArray &part : parts) {
    const qsizetype start = part.indexOf('<');
    const qsizetype end = part.indexOf('>');
    if (start >= 0 && end > start && part.contains("rel=\"next\"")) {
      return QUrl::fromEncoded(part.sliced(start + 1, end - start - 1));
    }
  }
  return {};
}

template <typename T>
using Promise = std::shared_ptr<QPromise<std::expected<T, GitHubError>>>;

template <typename T> Promise<T> startedPromise() {
  auto promise = std::make_shared<QPromise<std::expected<T, GitHubError>>>();
  promise->start();
  return promise;
}

template <typename T>
void settle(QPromise<std::expected<T, GitHubError>> &promise,
            std::expected<T, GitHubError> result) {
  promise.addResult(std::move(result));
  promise.finish();
}

// The pages of a listing of repositories.
struct Listing {
  QNetworkAccessManager *network = nullptr;
  QUrl baseUrl;
  QString token;
  QList<GitHubRepository> found;
  Promise<QList<GitHubRepository>> promise;
  QSet<QUrl> fetched;
};

// Pages of 100 repositories.
constexpr qsizetype maxPages = 100;

// Why the listing does not fetch `next`.
std::optional<GitHubError> pageError(const Listing &listing, const QUrl &next) {
  if (!sameOrigin(next, listing.baseUrl)) {
    return errorOf(Kind::Other,
                   GitHubClient::tr("GitHub gave a page on another host"));
  }
  if (listing.fetched.contains(next) || listing.fetched.size() >= maxPages) {
    return errorOf(Kind::Other,
                   GitHubClient::tr("GitHub gave pages with no end"));
  }
  return std::nullopt;
}

void fetchPage(const std::shared_ptr<Listing> &listing, const QUrl &url) {
  listing->fetched.insert(url);
  onAnswer(listing->network->get(requestFor(url, listing->token)),
           [listing](const Answer &answer) {
             if (auto error = failureOf(answer, status::ok, Call::Read)) {
               settle(*listing->promise,
                      std::expected<QList<GitHubRepository>, GitHubError>(
                          std::unexpected(*error)));
               return;
             }
             auto page = pageOf(answer.body);
             if (!page) {
               settle(*listing->promise,
                      std::expected<QList<GitHubRepository>, GitHubError>(
                          std::unexpected(page.error())));
               return;
             }
             listing->found.append(*std::move(page));
             const QUrl next = nextPage(answer.link);
             if (next.isEmpty()) {
               settle(*listing->promise,
                      std::expected<QList<GitHubRepository>, GitHubError>(
                          listing->found));
               return;
             }
             if (auto error = pageError(*listing, next)) {
               settle(*listing->promise,
                      std::expected<QList<GitHubRepository>, GitHubError>(
                          std::unexpected(*error)));
               return;
             }
             fetchPage(listing, next);
           });
}

} // namespace

QString gitHubTokenKey() { return u"github/token"_s; }

GitHubClient::GitHubClient(QNetworkAccessManager *network, QUrl baseUrl)
    : m_network(network), m_baseUrl(std::move(baseUrl)) {}

QUrl GitHubClient::defaultBaseUrl() {
  return QUrl(u"https://api.github.com"_s);
}

GitHubResult<GitHubAccount> GitHubClient::account(const QString &token) const {
  auto promise = startedPromise<GitHubAccount>();
  onAnswer(m_network->get(requestFor(urlOf(m_baseUrl, u"/user"_s), token)),
           [promise](const Answer &answer) {
             if (auto error = failureOf(answer, status::ok, Call::Read)) {
               settle(*promise, std::expected<GitHubAccount, GitHubError>(
                                    std::unexpected(*error)));
               return;
             }
             settle(*promise, accountOf(answer.body));
           });
  return promise->future();
}

GitHubResult<QList<GitHubRepository>>
GitHubClient::repositories(const QString &token) const {
  auto listing = std::make_shared<Listing>(
      Listing{.network = m_network,
              .baseUrl = m_baseUrl,
              .token = token,
              .found = {},
              .promise = startedPromise<QList<GitHubRepository>>(),
              .fetched = {}});
  QUrl first = urlOf(m_baseUrl, u"/user/repos"_s);
  first.setQuery(u"per_page=100"_s);
  fetchPage(listing, first);
  return listing->promise->future();
}

GitHubResult<GitHubRepository>
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
GitHubClient::create(const QString &token, const QString &name) const {
  auto promise = startedPromise<GitHubRepository>();
  QNetworkRequest request =
      requestFor(urlOf(m_baseUrl, u"/user/repos"_s), token);
  request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
  const QByteArray body =
      QJsonDocument(QJsonObject{{u"name"_s, name}, {u"private"_s, true}})
          .toJson(QJsonDocument::Compact);
  onAnswer(m_network->post(request, body), [promise](const Answer &answer) {
    if (auto error = failureOf(answer, status::created, Call::Create)) {
      settle(*promise, std::expected<GitHubRepository, GitHubError>(
                           std::unexpected(*error)));
      return;
    }
    settle(*promise, createdOf(answer.body));
  });
  return promise->future();
}

GitHubResult<GitHubAccount> signInToGitHub(const GitHubClient &client,
                                           SecretStore &store,
                                           const QString &token) {
  using Result = std::expected<GitHubAccount, GitHubError>;
  return client.account(token)
      .then([&store, token](const Result &account) {
        if (!account) {
          return QtFuture::makeReadyValueFuture(account);
        }
        return store.write(gitHubTokenKey(), token)
            .then([found = *account](
                      const std::expected<void, QString> &written) -> Result {
              if (!written) {
                return std::unexpected(errorOf(Kind::Other, written.error()));
              }
              return found;
            });
      })
      .unwrap();
}

QFuture<std::expected<void, QString>> signOutOfGitHub(SecretStore &store) {
  return store.remove(gitHubTokenKey());
}

QFuture<std::expected<GitLogin, QString>> gitHubLogin(SecretStore &store,
                                                      const QString &userName) {
  return store.read(gitHubTokenKey())
      .then([userName](const std::expected<QString, QString> &token)
                -> std::expected<GitLogin, QString> {
        if (!token) {
          return std::unexpected(token.error());
        }
        if (token->isEmpty()) {
          return std::unexpected(GitHubClient::tr(
              "The app has no GitHub token. Sign in to GitHub again"));
        }
        return GitLogin{.userName = userName, .password = *token};
      });
}
