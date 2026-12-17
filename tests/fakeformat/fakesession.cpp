#include "fakesession.h"

#include <QUuid>

#include <memory>
#include <optional>

using namespace Qt::StringLiterals;

FakeSession::FakeSession(QObject *parent) : QObject(parent) {
  m_saver.setBytes(
      [this]() -> std::optional<QByteArray> { return m_text.toUtf8(); });
  connect(&m_saver, &DocumentSaver::failed, this, &FakeSession::failed);
  connect(&m_saver, &DocumentSaver::notified, this, &FakeSession::notified);
}

Workspace *FakeSession::workspace() const { return m_workspace; }

void FakeSession::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  // The saver gets documentChanged before the session.
  m_saver.setWorkspace(workspace);
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this,
            &FakeSession::documentChanged);
  }
  Q_EMIT workspaceChanged();
  if (m_workspace && !m_workspace->documentPath().isEmpty()) {
    documentChanged();
  }
}

QString FakeSession::text() const { return m_text; }

void FakeSession::setText(const QString &text) {
  if (text == m_text) {
    return;
  }
  m_text = text;
  m_saver.changed(true);
  Q_EMIT textChanged();
}

void FakeSession::documentChanged() {
  const int load = m_workspace->documentLoad();
  if (load == m_saver.load() || m_workspace->documentFormat() != u"fake") {
    return;
  }
  const int read = ++m_read;
  const QString path = m_workspace->documentPath();
  const QUuid repository = QUuid::fromString(m_workspace->repositoryId());
  m_workspace
      ->work<FileContent>(
          repository,
          [path](DocumentWork &work) { return work.files->read(path); })
      .then(this, [this, read, load, repository,
                   path](const std::expected<FileContent, QString> &content) {
        if (read != m_read) {
          return;
        }
        if (!content) {
          Q_EMIT failed(content.error());
          return;
        }
        m_text = QString::fromUtf8(content->bytes);
        m_saver.setDocument(load,
                            {.repository = repository,
                             .path = path,
                             .stamp = content->stamp,
                             .bytes = content->bytes},
                            std::make_shared<SaveChain>());
        Q_EMIT textChanged();
      });
}
