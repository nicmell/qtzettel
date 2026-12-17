#include "opennote.h"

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
