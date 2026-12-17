#include "documentfile.h"

#include "fileoperations.h"

#include <StorageKit/FileInfo.h>

#include <QUuid>

namespace {

struct FileFacts {
  qint64 size = -1;
  QDateTime modified;
  int openCount = 0;
};

std::expected<FileFacts, QString> factsOf(const DocumentWork &work,
                                          const QString &path) {
  const auto entries = work.files->list(parentOf(path));
  if (!entries) {
    return std::unexpected(entries.error());
  }
  FileFacts facts;
  const QString name = nameOf(path);
  for (const StorageKit::FileInfo &entry : *entries) {
    if (entry.fileName() == name) {
      facts.size = entry.size();
      facts.modified = entry.lastModified();
    }
  }
  if (work.state != nullptr) {
    if (const auto counts = work.state->openCounts()) {
      facts.openCount = counts->value(path);
    }
  }
  return facts;
}

} // namespace

DocumentFile::DocumentFile(QObject *parent) : QObject(parent) {}

Workspace *DocumentFile::workspace() const { return m_workspace; }

void DocumentFile::setWorkspace(Workspace *workspace) {
  if (workspace != m_workspace) {
    m_workspace = workspace;
    Q_EMIT workspaceChanged();
  }
}

QString DocumentFile::name() const { return nameOf(m_path); }

QString DocumentFile::folder() const { return parentOf(m_path); }

qint64 DocumentFile::size() const { return m_size; }

QDateTime DocumentFile::modified() const { return m_modified; }

int DocumentFile::openCount() const { return m_openCount; }

void DocumentFile::read() {
  if (!m_workspace) {
    return;
  }
  const int read = ++m_read;
  m_path = m_workspace->documentPath();
  m_size = -1;
  m_modified = {};
  m_openCount = 0;
  Q_EMIT changed();
  if (m_path.isEmpty()) {
    return;
  }
  m_workspace
      ->work<FileFacts>(
          QUuid::fromString(m_workspace->repositoryId()),
          [path = m_path](DocumentWork &work) { return factsOf(work, path); })
      .then(this, [this, read](const std::expected<FileFacts, QString> &facts) {
        if (read != m_read) {
          return;
        }
        if (!facts) {
          if (m_workspace) {
            Q_EMIT m_workspace->failed(facts.error());
          }
          return;
        }
        m_size = facts->size;
        m_modified = facts->modified;
        m_openCount = facts->openCount;
        Q_EMIT changed();
      });
}
