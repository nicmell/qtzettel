#include "linkrouter.h"

#include "filenames.h"
#include "fileoperations.h"
#include "htmlentities.h"
#include "linkresolver.h"
#include "markdownformat.h"
#include "richtextwriter.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QMetaObject>
#include <QUrl>

#include <optional>

using namespace Qt::StringLiterals;

namespace {

// The file name that `target` names, with no fragment.
QString nameOfTarget(const QString &target) {
  const QString decoded =
      decodeEntities(QUrl::fromPercentEncoding(target.toUtf8()));
  return nameOf(decoded.section(u'#', 0, 0).trimmed());
}

// Q-06: the title of the note `name`, with no note extension.
QString titleOf(const QString &name, const FormatRegistry &formats) {
  const DocumentFormat *format = formats.formatOf(name);
  return format != nullptr && format->isNote()
             ? FileNames::stemOf(name).toString()
             : name;
}

} // namespace

LinkRouter::LinkRouter(QObject *parent) : QObject(parent) {}

NoteSession *LinkRouter::session() const { return m_session; }

void LinkRouter::setSession(NoteSession *session) {
  if (session == m_session) {
    return;
  }
  if (m_session) {
    disconnect(m_session, nullptr, this, nullptr);
  }
  m_session = session;
  if (m_session) {
    connect(m_session, &NoteSession::noteChanged, this,
            &LinkRouter::showOpenedHeading);
    connect(m_session, &NoteSession::workspaceChanged, this,
            &LinkRouter::takeWorkspace);
  }
  takeWorkspace();
  Q_EMIT sessionChanged();
}

void LinkRouter::takeWorkspace() {
  Workspace *workspace = m_session ? m_session->workspace() : nullptr;
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::fragmentRequested, this,
            &LinkRouter::showHeading);
  }
}

void LinkRouter::activate(const QString &href) {
  if (!m_workspace) {
    return;
  }
  const std::optional<ViewerLink> link = viewerLinkOf(href);
  if (!link) {
    openOutside(href);
    return;
  }
  switch (link->kind) {
  case ViewerLink::Kind::Link:
    openTarget(link->value);
    break;
  case ViewerLink::Kind::Line:
    Q_EMIT lineRequested(link->value.toInt());
    break;
  case ViewerLink::Kind::Footnote:
    Q_EMIT footnoteRequested(link->value.toInt());
    break;
  case ViewerLink::Kind::Spoiler:
    Q_EMIT spoilerRequested(link->value.toInt());
    break;
  case ViewerLink::Kind::Tag:
    m_workspace->requestSearch({.attribute = u"tags"_s, .value = link->value});
    break;
  case ViewerLink::Kind::Author:
    m_workspace->requestSearch(
        {.attribute = u"authors"_s, .value = link->value});
    break;
  }
}

QString LinkRouter::targetOf(const QString &href) {
  const std::optional<ViewerLink> link = viewerLinkOf(href);
  if (!link) {
    return href;
  }
  switch (link->kind) {
  case ViewerLink::Kind::Link:
    return link->value;
  case ViewerLink::Kind::Tag:
    return u'#' + link->value;
  case ViewerLink::Kind::Author:
    return u'@' + link->value;
  case ViewerLink::Kind::Line:
  case ViewerLink::Kind::Footnote:
  case ViewerLink::Kind::Spoiler:
    return {};
  }
  return {};
}

void LinkRouter::copyTarget(const QString &href) {
  QGuiApplication::clipboard()->setText(targetOf(href));
}

int LinkRouter::spoilerOf(const QString &href) {
  const std::optional<ViewerLink> link = viewerLinkOf(href);
  return link && link->kind == ViewerLink::Kind::Spoiler ? link->value.toInt()
                                                         : -1;
}

void LinkRouter::createNote(const QString &title) {
  if (m_workspace) {
    m_workspace->createDocument(
        {.formatId = MarkdownFormat().id(),
         .folder = parentOf(m_workspace->documentPath()),
         .title = title});
  }
}

void LinkRouter::openTarget(const QString &target) {
  const NoteContent &note = m_session->note();
  const ResolvedLink link =
      note.links.resolve({.target = target, .notePath = note.path});
  switch (link.kind) {
  case LinkKind::Note:
    m_workspace->openDocument(link.path, link.fragment);
    break;
  // LINK-05
  case LinkKind::Folder:
    m_workspace->setFolder(link.path);
    Q_EMIT folderShown();
    break;
  case LinkKind::Outside:
    openOutside(link.path);
    break;
  case LinkKind::Invalid: {
    const QString name = nameOfTarget(target);
    // LST-04: a link with the extension of another format names no note.
    if (const DocumentFormat *format = m_workspace->formats().formatOf(name);
        format != nullptr && !format->isNote()) {
      Q_EMIT failed(tr("No file has the name %1").arg(name));
    } else if (const QString title = titleOf(name, m_workspace->formats());
               !title.isEmpty()) {
      Q_EMIT noteOffered(title);
    } else {
      Q_EMIT failed(tr("No note and no folder has the name %1").arg(target));
    }
    break;
  }
  }
}

// LINK-10
void LinkRouter::openOutside(const QString &target) {
  if (!QDesktopServices::openUrl(QUrl(target))) {
    Q_EMIT failed(tr("No app opens %1").arg(target));
  }
}

void LinkRouter::showOpenedHeading() {
  const int load = m_session->load();
  if (load == m_shownLoad || !m_workspace ||
      load != m_workspace->documentLoad()) {
    return;
  }
  m_shownLoad = load;
  const QString heading = m_workspace->documentFragment();
  if (heading.isEmpty()) {
    return;
  }
  // The rows of the note are new only after each receiver of noteChanged().
  QMetaObject::invokeMethod(
      this, [this, heading] { showHeading(heading); }, Qt::QueuedConnection);
}

void LinkRouter::showHeading(const QString &heading) {
  if (m_session && m_workspace &&
      m_session->path() == m_workspace->documentPath()) {
    Q_EMIT headingRequested(heading);
  }
}
