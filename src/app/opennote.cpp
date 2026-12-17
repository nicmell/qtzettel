#include "opennote.h"

#include "filenames.h"
#include "fileoperations.h"

#include <QDesktopServices>

using namespace Qt::StringLiterals;

OpenNote::OpenNote(QObject *parent) : QObject(parent) {}

Workspace *OpenNote::workspace() const { return m_workspace; }

void OpenNote::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this, &OpenNote::changed);
  }
  Q_EMIT workspaceChanged();
  Q_EMIT changed();
}

QString OpenNote::path() const {
  return m_workspace ? m_workspace->documentPath() : QString();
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
  if (m_workspace && !path().isEmpty()) {
    m_workspace->rename({.path = path(), .newName = newName});
  }
}

void OpenNote::moveToBin() {
  if (m_workspace && !path().isEmpty()) {
    m_workspace->moveToBin({path()});
  }
}

void OpenNote::showInFolder() {
  if (!m_workspace || path().isEmpty()) {
    return;
  }
  const QUrl folder = m_workspace->fileUrl(parentOf(path()));
  if (!QDesktopServices::openUrl(folder)) {
    Q_EMIT failed(tr("No app opens %1").arg(folder.toLocalFile()));
  }
}

void OpenNote::searchTag(const QString &tag) {
  if (m_workspace) {
    m_workspace->requestSearch({.attribute = u"tags"_s, .value = tag});
  }
}

const NoteMetadata &OpenNote::metadata() const {
  static const NoteMetadata none;
  return m_workspace ? m_workspace->note().metadata : none;
}
