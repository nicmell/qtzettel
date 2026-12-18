#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QtClassHelperMacros>

#include <tuple>
#include <utility>

// A request that GitHubServer got.
struct HttpRequest {
  QByteArray method;
  // The path with the query.
  QByteArray target;
  // The lines of the head after the request line.
  QList<QByteArray> headerLines;
  QByteArray body;
};

// The value of the header `name` of `request`, or an empty value.
inline QByteArray headerOf(const HttpRequest &request, QByteArrayView name) {
  for (const QByteArray &line : request.headerLines) {
    const qsizetype colon = line.indexOf(':');
    if (colon > 0 &&
        line.first(colon).trimmed().compare(name, Qt::CaseInsensitive) == 0) {
      return line.sliced(colon + 1).trimmed();
    }
  }
  return {};
}

struct HttpAnswer {
  int status = 200;
  QList<std::pair<QByteArray, QByteArray>> headers;
  QByteArray body;
};

// An HTTP server on the loopback address, on the thread of the test, in place
// of the API of GitHub. It answers each request with the answer for its method
// and target, or with 404, and records it.
class GitHubServer {
public:
  explicit GitHubServer(
      const QHostAddress &address = QHostAddress(QHostAddress::LocalHost)) {
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server,
                     [this] { accept(); });
    std::ignore = m_server.listen(address);
  }
  ~GitHubServer() = default;
  Q_DISABLE_COPY_MOVE(GitHubServer)

  [[nodiscard]] bool isListening() const { return m_server.isListening(); }
  [[nodiscard]] QUrl url() const {
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(m_server.serverAddress().toString());
    url.setPort(m_server.serverPort());
    return url;
  }
  // `target` is the path with the query.
  void on(const QByteArray &method, const QByteArray &target,
          HttpAnswer answer) {
    m_answers.insert(method + ' ' + target, std::move(answer));
  }
  [[nodiscard]] const QList<HttpRequest> &requests() const {
    return m_requests;
  }
  // Keeps the answers until release().
  void hold() { m_held = true; }
  void release() {
    m_held = false;
    for (const auto &[socket, answer] : std::as_const(m_waiting)) {
      if (socket) {
        write(*socket, answer);
      }
    }
    m_waiting.clear();
  }

private:
  void accept() {
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
      QObject::connect(socket, &QTcpSocket::readyRead, socket,
                       [this, socket] { read(*socket); });
      QObject::connect(socket, &QTcpSocket::disconnected, socket,
                       &QObject::deleteLater);
    }
  }

  // Answers each whole request in the buffer of `socket`.
  void read(QTcpSocket &socket) {
    while (true) {
      const QByteArray buffered = socket.peek(socket.bytesAvailable());
      const qsizetype headEnd = buffered.indexOf("\r\n\r\n");
      if (headEnd < 0) {
        return;
      }
      HttpRequest request = headOf(buffered.first(headEnd));
      const qsizetype bodySize =
          headerOf(request, "content-length").toLongLong();
      if (buffered.size() < headEnd + 4 + bodySize) {
        return;
      }
      std::ignore = socket.read(headEnd + 4);
      request.body = socket.read(bodySize);
      m_requests.append(request);
      HttpAnswer answer = m_answers.value(
          request.method + ' ' + request.target,
          HttpAnswer{
              .status = 404, .headers = {}, .body = R"({"message":"x"})"});
      if (m_held) {
        m_waiting.append({&socket, std::move(answer)});
      } else {
        write(socket, answer);
      }
    }
  }

  static HttpRequest headOf(const QByteArray &head) {
    QList<QByteArray> lines = head.split('\n');
    const QList<QByteArray> requestLine =
        lines.takeFirst().trimmed().split(' ');
    HttpRequest request;
    request.method = requestLine.value(0);
    request.target = requestLine.value(1);
    for (const QByteArray &line : std::as_const(lines)) {
      request.headerLines.append(line.trimmed());
    }
    return request;
  }

  static void write(QTcpSocket &socket, const HttpAnswer &answer) {
    QByteArray head =
        "HTTP/1.1 " + QByteArray::number(answer.status) + " Answer\r\n";
    for (const auto &[name, value] : answer.headers) {
      head += name + ": " + value + "\r\n";
    }
    head += "Content-Type: application/json\r\nContent-Length: " +
            QByteArray::number(answer.body.size()) + "\r\n\r\n";
    std::ignore = socket.write(head + answer.body);
  }

  QTcpServer m_server;
  QHash<QByteArray, HttpAnswer> m_answers;
  QList<HttpRequest> m_requests;
  bool m_held = false;
  QList<std::pair<QPointer<QTcpSocket>, HttpAnswer>> m_waiting;
};
