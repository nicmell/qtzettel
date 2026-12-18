#pragma once

#include "testhelpers.h"

#include <QByteArray>
#include <QByteArrayList>
#include <QDeadlineTimer>
#include <QFileInfo>
#include <QHostAddress>
#include <QProcess>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTcpServer>
#include <QTemporaryDir>

inline constexpr auto sshd = "/usr/sbin/sshd";
inline constexpr int serverStartMs = 10'000;
inline constexpr int serverLogMs = 200;
inline constexpr int serverStartTries = 5;

// A free port of the loopback address, which another program can take first.
inline quint16 freePort() {
  QTcpServer server;
  return server.listen(QHostAddress::LocalHost) ? server.serverPort() : 0;
}

// An sshd of the current user on a free port of 127.0.0.1, with a host key of
// its own, which accepts the keys of `authorizedLines` and runs the Git tools
// of the PATH of the test. It stops at its end. A key runs only git-shell, so
// an sshd that a crashed test leaves gives no shell.
class SshServer {
public:
  explicit SshServer(const QStringList &authorizedLines) {
    const QString git = QStandardPaths::findExecutable(QStringLiteral("git"));
    const QString gitShell =
        QStandardPaths::findExecutable(QStringLiteral("git-shell"));
    QStringList restricted;
    restricted.reserve(authorizedLines.size());
    for (const QString &line : authorizedLines) {
      restricted.append(QStringLiteral("restrict,command=\"%1 -c "
                                       "\\\"$SSH_ORIGINAL_COMMAND\\\"\" %2")
                            .arg(gitShell, line));
    }
    if (!m_folder.isValid() || git.isEmpty() || gitShell.isEmpty() ||
        !writeFile(m_folder.filePath(QStringLiteral("authorized_keys")),
                   (restricted.join(u'\n') + u'\n').toUtf8()) ||
        !makeHostKey(QStringLiteral("ed25519")) ||
        !makeHostKey(QStringLiteral("ecdsa"))) {
      return;
    }
    // Another program can take the port of freePort() before sshd binds it.
    for (int tries = 0; tries < serverStartTries && !m_running; ++tries) {
      m_running = start(QFileInfo(git).absolutePath());
    }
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
    return QStringLiteral("ssh://%1@127.0.0.1:%2%3")
        .arg(qEnvironmentVariable("USER"), QString::number(m_port), path);
  }
  [[nodiscard]] QString knownHost() const {
    return QStringLiteral("[127.0.0.1]:%1").arg(m_port);
  }
  // The line of the known hosts for the host key of `type`, ed25519 or ecdsa.
  [[nodiscard]] QByteArray knownHostLine(const QString &type) const {
    const QByteArrayList fields =
        contentOf(m_folder.filePath(QStringLiteral("host_%1.pub").arg(type)))
            .split(' ');
    return fields.size() < 2 ? QByteArray()
                             : knownHost().toUtf8() + ' ' + fields.at(0) + ' ' +
                                   fields.at(1) + '\n';
  }

private:
  // Starts sshd on a free port. False when it does not listen.
  bool start(const QString &gitFolder) {
    m_port = freePort();
    m_output.clear();
    if (m_port == 0) {
      return false;
    }
    const QString configuration =
        QStringLiteral(
            "Port %1\nListenAddress 127.0.0.1\nHostKey %2_ed25519\n"
            "HostKey %2_ecdsa\nAuthorizedKeysFile %3\nPidFile %4\nStrictModes "
            "no\nUsePAM no\n"
            "PasswordAuthentication no\nKbdInteractiveAuthentication no\n"
            "PubkeyAuthentication yes\nLogLevel VERBOSE\n"
            "SetEnv PATH=%5:/usr/bin:/bin\n")
            .arg(QString::number(m_port),
                 m_folder.filePath(QStringLiteral("host")),
                 m_folder.filePath(QStringLiteral("authorized_keys")),
                 m_folder.filePath(QStringLiteral("sshd.pid")), gitFolder);
    if (!writeFile(m_folder.filePath(QStringLiteral("sshd_config")),
                   configuration.toUtf8())) {
      return false;
    }
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    m_process.start(QString::fromLatin1(sshd),
                    {QStringLiteral("-D"), QStringLiteral("-e"),
                     QStringLiteral("-f"),
                     m_folder.filePath(QStringLiteral("sshd_config"))});
    const QDeadlineTimer deadline(serverStartMs);
    while (!m_output.contains("Server listening") && !deadline.hasExpired() &&
           m_process.waitForReadyRead(
               static_cast<int>(deadline.remainingTime()))) {
      m_output += m_process.readAll();
    }
    if (m_output.contains("Server listening")) {
      return true;
    }
    m_process.kill();
    std::ignore = m_process.waitForFinished();
    return false;
  }

  bool makeHostKey(const QString &type) {
    return QProcess::execute(
               QStringLiteral("ssh-keygen"),
               {QStringLiteral("-q"), QStringLiteral("-t"), type,
                QStringLiteral("-N"), QString(), QStringLiteral("-f"),
                m_folder.filePath(QStringLiteral("host_") + type)}) == 0;
  }

  QTemporaryDir m_folder;
  QProcess m_process;
  quint16 m_port = 0;
  QByteArray m_output;
  bool m_running = false;
};
