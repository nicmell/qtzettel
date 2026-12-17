#include "opennote.h"

#include "filenames.h"
#include "fileoperations.h"

#include <QDesktopServices>

using namespace Qt::StringLiterals;

OpenNote::OpenNote(QObject *parent) : QObject(parent) {}

NoteSession *OpenNote::session() const { return m_session; }

void OpenNote::setSession(NoteSession *session) {
  if (session == m_session) {
    return;
  }
  if (m_session) {
    disconnect(m_session, nullptr, this, nullptr);
  }
  m_session = session;
  if (m_session) {
    connect(m_session, &NoteSession::noteChanged, this, &OpenNote::changed);
  }
  Q_EMIT sessionChanged();
  Q_EMIT changed();
}

QString OpenNote::path() const {
  return m_session ? m_session->path() : QString();
}

QString OpenNote::noteId() const { return metadata().noteId; }

int OpenNote::words() const { return metadata().words; }

int OpenNote::characters() const { return metadata().characters; }

int OpenNote::readingMinutes() const { return metadata().readingMinutes; }

QStringList OpenNote::tags() const {
  QStringList tags;
  const QList<NoteName> &names = metadata().tags;
  tags.reserve(names.size());
  for (const NoteName &tag : names) {
    tags.append(tag.display);
  }
  return tags;
}

QString OpenNote::editableName() const {
  return FileNames::stemOf(nameOf(path())).toString();
}

void OpenNote::rename(const QString &newName) {
  if (Workspace *workspace = this->workspace();
      workspace != nullptr && !path().isEmpty()) {
    workspace->rename({.path = path(), .newName = newName});
  }
}

void OpenNote::moveToBin() {
  if (Workspace *workspace = this->workspace();
      workspace != nullptr && !path().isEmpty()) {
    workspace->moveToBin({path()});
  }
}

void OpenNote::showInFolder() {
  const Workspace *workspace = this->workspace();
  if (workspace == nullptr || path().isEmpty()) {
    return;
  }
  const QUrl folder = workspace->fileUrl(parentOf(path()));
  if (!QDesktopServices::openUrl(folder)) {
    Q_EMIT failed(tr("No app opens %1").arg(folder.toLocalFile()));
  }
}

void OpenNote::searchTag(const QString &tag) {
  if (Workspace *workspace = this->workspace()) {
    workspace->requestSearch({.attribute = u"tags"_s, .value = tag});
  }
}

const NoteMetadata &OpenNote::metadata() const {
  static const NoteMetadata none;
  return m_session ? m_session->note().metadata : none;
}

Workspace *OpenNote::workspace() const {
  return m_session ? m_session->workspace() : nullptr;
}
