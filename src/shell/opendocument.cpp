#include "opendocument.h"

#include "filenames.h"
#include "fileoperations.h"

#include <QDesktopServices>
#include <QTimer>

OpenDocument::OpenDocument(QObject *parent) : QObject(parent) {}

Workspace *OpenDocument::workspace() const { return m_workspace; }

void OpenDocument::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this,
            &OpenDocument::documentChanged);
  }
  Q_EMIT workspaceChanged();
  documentChanged();
}

FormatViews *OpenDocument::formats() const { return m_formats; }

void OpenDocument::setFormats(FormatViews *formats) {
  if (formats == m_formats) {
    return;
  }
  m_formats = formats;
  Q_EMIT formatsChanged();
  documentChanged();
}

QUrl OpenDocument::view() const { return m_view.view; }

QList<FormatPanel> OpenDocument::panels() const { return m_view.panels; }

QString OpenDocument::editableName() const {
  return m_workspace
             ? FileNames::stemOf(nameOf(m_workspace->documentPath())).toString()
             : QString();
}

void OpenDocument::rename(const QString &newName) {
  if (m_workspace && !m_workspace->documentPath().isEmpty()) {
    m_workspace->rename(
        {.path = m_workspace->documentPath(), .newName = newName});
  }
}

void OpenDocument::moveToBin() {
  if (m_workspace && !m_workspace->documentPath().isEmpty()) {
    m_workspace->moveToBin({m_workspace->documentPath()});
  }
}

void OpenDocument::showInFolder() {
  if (!m_workspace || m_workspace->documentPath().isEmpty()) {
    return;
  }
  const QUrl folder =
      m_workspace->fileUrl(parentOf(m_workspace->documentPath()));
  if (!QDesktopServices::openUrl(folder)) {
    Q_EMIT failed(tr("No app opens %1").arg(folder.toLocalFile()));
  }
}

void OpenDocument::leave() {
  if (m_workspace) {
    m_workspace->leaveDocument();
  }
}

void OpenDocument::documentChanged() {
  if (!m_workspace || !m_formats) {
    return;
  }
  const QString format = m_workspace->documentFormat();
  if (!format.isEmpty() && m_formats->viewOf(format).view.isEmpty()) {
    openOutside(m_workspace->documentPath());
  }
  updateView();
  Q_EMIT changed();
}

void OpenDocument::openOutside(const QString &path) {
  const QUrl file = m_workspace->fileUrl(path);
  if (!QDesktopServices::openUrl(file)) {
    Q_EMIT failed(tr("No app opens %1").arg(file.toLocalFile()));
  }
  // After the other handlers of the change.
  QTimer::singleShot(0, this, [workspace = m_workspace, path] {
    if (workspace && workspace->documentPath() == path) {
      workspace->setDocumentPath({});
    }
  });
}

void OpenDocument::updateView() {
  FormatView view = m_formats->viewOf(m_workspace->documentFormat());
  if (view.view.isEmpty()) {
    const DocumentFormat *notes = m_workspace->formats().noteFormat();
    view = m_formats->viewOf(notes != nullptr ? notes->id() : QString());
  }
  if (view.formatId != m_view.formatId) {
    m_view = std::move(view);
    Q_EMIT viewChanged();
  }
}
