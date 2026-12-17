#include "notesession.h"

#include "documentindex.h"
#include "fileoperations.h"
#include "htmlentities.h"
#include "localstate.h"
#include "markdownformat.h"
#include "repositoryconfig.h"
#include "tasks.h"

#include <StorageKit/FileInfo.h>

#include <QDir>
#include <QJsonObject>
#include <QUrl>

#include <algorithm>
#include <optional>
#include <utility>
#include <variant>

using namespace Qt::StringLiterals;

namespace {

// An image source, and the note that holds it.
struct NoteImage {
  QString source;
  QString notePath;
};

// VIEW-14: the path of the file of `image` in the repository, from the root
// for a leading /, else from the folder of the note. None for a path above the
// root.
std::optional<QString> imagePathOf(const NoteImage &image) {
  const QString decoded =
      decodeEntities(QUrl::fromPercentEncoding(image.source.toUtf8()));
  QString cleaned = QDir::cleanPath(
      decoded.startsWith(u'/') ? decoded.sliced(1)
                               : pathIn(parentOf(image.notePath), decoded));
  if (cleaned.isEmpty() || cleaned == u"." || cleaned == u".." ||
      cleaned.startsWith(u"../") || cleaned.startsWith(u'/')) {
    return std::nullopt;
  }
  return cleaned;
}

QStringList fileNamesIn(const FileStore &store, const QString &folder) {
  QStringList names;
  if (const auto entries = store.list(folder)) {
    for (const StorageKit::FileInfo &entry : *entries) {
      if (!entry.isDir()) {
        names.append(entry.fileName());
      }
    }
  }
  return names;
}

// `name` of `names`, else the name that differs from it only in letter case,
// else an empty name.
QString nameLike(const QStringList &names, const QString &name) {
  if (names.contains(name)) {
    return name;
  }
  const auto found = std::ranges::find_if(names, [&name](const QString &entry) {
    return entry.compare(name, Qt::CaseInsensitive) == 0;
  });
  return found == names.cend() ? QString() : *found;
}

QHash<QString, QString> imageFilesOf(const FileStore &store,
                                     const QString &notePath,
                                     const QStringList &sources) {
  QHash<QString, QString> files;
  QHash<QString, QStringList> listings;
  for (const QString &source : sources) {
    if (hasUriScheme(source)) {
      continue;
    }
    const std::optional<QString> path =
        imagePathOf({.source = source, .notePath = notePath});
    if (!path) {
      files.insert(source, {});
      continue;
    }
    const QString folder = parentOf(*path);
    if (!listings.contains(folder)) {
      listings.insert(folder, fileNamesIn(store, folder));
    }
    const QString name = nameLike(listings.value(folder), nameOf(*path));
    files.insert(source, name.isEmpty() ? QString() : pathIn(folder, name));
  }
  return files;
}

EditorState editorStateOf(const QJsonObject &state) {
  return {.cursor = state.value(u"cursor"_s).toInt(),
          .locked = state.value(u"locked"_s).toBool()};
}

// The note at `path`. None when the repository is no longer open: the
// workspace closed the document.
std::expected<std::optional<NoteContent>, QString>
readNote(DocumentWork &work, const QString &path) {
  if (work.index == nullptr || work.state == nullptr) {
    return std::nullopt;
  }
  if (!*work.config) {
    return std::unexpected(work.config->error());
  }
  auto content = work.files->read(path);
  if (!content) {
    return std::unexpected(content.error());
  }
  auto links = work.index->linkResolver();
  if (!links) {
    return std::unexpected(links.error());
  }
  const auto openCounts = work.state->openCounts();
  if (!openCounts) {
    return std::unexpected(openCounts.error());
  }
  DecodedText decoded = decodeText(content->bytes);
  NoteContent note{
      .path = path,
      .text = std::move(decoded.text),
      .file = NoteFile{decoded.file, content->stamp},
      .bytes = std::move(content->bytes),
      .metadata = {},
      .openCount = openCounts->value(path),
      .links = std::move(*links),
      .images = {},
      // Best effort: a note opens also without its editor state.
      .editor = editorStateOf(
          work.state->documentState(path).value_or(QJsonObject())),
  };
  note.metadata =
      readMetadata({.fileName = nameOf(path),
                    .modified = note.file.stamp.modified,
                    .text = note.text},
                   **work.config, work.repository->properties.titleSource);
  note.images = imageFilesOf(*work.files, path, note.metadata.images);
  return note;
}

// The read that a view showed when the user tapped a task.
struct ShownNote {
  QString path;
  QString text;
  NoteFile file;
};

// True when the index knows the file at `path` as `stamp` holds it: the app
// made the change.
bool indexKnows(const DocumentWork &work, const QString &path,
                const FileStamp &stamp) {
  if (work.index == nullptr) {
    return false;
  }
  const auto row = work.index->documentAt(path);
  return row && *row && (*row)->modified == stamp.modified;
}

std::expected<void, QString> toggleOn(DocumentWork &work,
                                      const ShownNote &shown, int line,
                                      SaveChain &chain) {
  const QString &path = shown.path;
  const auto disk = work.files->read(path);
  if (!disk) {
    return std::unexpected(disk.error());
  }
  // The file holds the shown read, or what the writes of the load made of it.
  const bool current = disk->stamp == chain.baseOf(shown.file.stamp);
  if (!current && indexKnows(work, path, disk->stamp)) {
    return std::unexpected(
        NoteSession::tr("%1 changed, so the tap did nothing").arg(path));
  }
  // Another app changed the file: the save of the shown read makes a conflict
  // copy.
  const DecodedText base =
      current ? decodeText(disk->bytes)
              : DecodedText{.text = shown.text,
                            .file = static_cast<const TextFile &>(shown.file)};
  const FileStamp stamp = current ? disk->stamp : shown.file.stamp;
  const std::optional<QString> text = withTaskToggled(base.text, line);
  if (!text) {
    return std::unexpected(NoteSession::tr("Line %1 of %2 holds no task")
                               .arg(QString::number(line + 1), path));
  }
  const auto bytes = encodeText(*text, base.file);
  if (!bytes) {
    return std::unexpected(NoteSession::tr("%1: %2").arg(path, bytes.error()));
  }
  const auto saved = work.files->save(path, *bytes, stamp);
  if (!saved) {
    return std::unexpected(saved.error());
  }
  if (const auto *copy = std::get_if<ConflictCopy>(&*saved)) {
    work.written.append(copy->path);
    return std::unexpected(
        NoteSession::tr("%1 changed outside the app, so the tap went to %2")
            .arg(path, copy->path));
  }
  chain.wrote(stamp, std::get<FileStamp>(*saved));
  work.written.append(path);
  return {};
}

} // namespace

NoteSession::NoteSession(QObject *parent) : QObject(parent) {}

Workspace *NoteSession::workspace() const { return m_workspace; }

void NoteSession::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this,
            &NoteSession::documentChanged);
  }
  Q_EMIT workspaceChanged();
  if (m_workspace && !m_workspace->documentPath().isEmpty()) {
    documentChanged();
  }
}

int NoteSession::load() const { return m_load; }

QUuid NoteSession::repository() const { return m_repository; }

QString NoteSession::path() const { return m_note.path; }

QString NoteSession::text() const { return m_note.text; }

const NoteContent &NoteSession::note() const { return m_note; }

std::shared_ptr<SaveChain> NoteSession::chain() const { return m_chain; }

void NoteSession::setEditorState(const QString &path, EditorState state) {
  if (!m_workspace) {
    return;
  }
  const QJsonObject json{{u"cursor"_s, state.cursor},
                         {u"locked"_s, state.locked}};
  m_workspace
      ->work<void>(
          QUuid::fromString(m_workspace->repositoryId()),
          [path, json](DocumentWork &work) -> std::expected<void, QString> {
            // The state of a note of another repository went before
            // the switch.
            if (work.state == nullptr) {
              return {};
            }
            return work.state->setDocumentState(path, json);
          })
      .then(this, [this](const std::expected<void, QString> &stored) {
        if (!stored) {
          fail(stored.error());
        }
      });
}

void NoteSession::toggleTask(int line) {
  if (!m_workspace || m_note.path.isEmpty()) {
    return;
  }
  // The text that the user typed reaches its file first.
  m_workspace->leaveDocument();
  m_workspace
      ->work<void>(m_repository,
                   [shown = ShownNote{.path = m_note.path,
                                      .text = m_note.text,
                                      .file = m_note.file},
                    line, chain = m_chain](DocumentWork &work) {
                     return toggleOn(work, shown, line, *chain);
                   })
      .then(this, [this, path = m_note.path](
                      const std::expected<void, QString> &toggled) {
        // After a write, the workspace tells the change of the document.
        if (toggled) {
          return;
        }
        fail(toggled.error());
        // The views show what the file holds.
        if (m_workspace && m_workspace->documentLoad() == m_load &&
            m_workspace->documentPath() == path) {
          read(m_load, path);
        }
      });
}

void NoteSession::documentChanged() {
  const QString path = m_workspace->documentPath();
  // A document of another format closes the note.
  if (!path.isEmpty() &&
      m_workspace->documentFormat() == MarkdownFormat().id()) {
    // The same note after a rename or a move: a task tap goes to the new path
    // before the read ends.
    if (m_workspace->documentLoad() == m_load) {
      m_note.path = path;
    }
    read(m_workspace->documentLoad(), path);
    return;
  }
  ++m_read;
  m_load = m_workspace->documentLoad();
  m_repository = {};
  m_note = {};
  m_chain = std::make_shared<SaveChain>();
  Q_EMIT noteChanged();
}

void NoteSession::read(int load, const QString &path) {
  const int read = ++m_read;
  const QUuid repository = QUuid::fromString(m_workspace->repositoryId());
  m_workspace
      ->work<std::optional<NoteContent>>(
          repository,
          [path](DocumentWork &work) { return readNote(work, path); })
      .then(
          this,
          [this, read, load, repository](
              const std::expected<std::optional<NoteContent>, QString> &note) {
            if (read != m_read) {
              return;
            }
            if (!note) {
              fail(note.error());
              // The views keep the note that they show.
              if (load != m_load && m_workspace) {
                m_workspace->cancelOpen(load);
              }
              return;
            }
            if (!*note) {
              return;
            }
            if (load != m_load) {
              m_chain = std::make_shared<SaveChain>();
            }
            m_load = load;
            m_repository = repository;
            m_note = **note;
            Q_EMIT noteChanged();
          });
}

void NoteSession::fail(const QString &message) {
  if (m_workspace) {
    Q_EMIT m_workspace->failed(message);
  }
}
