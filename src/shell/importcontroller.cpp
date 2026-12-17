#include "importcontroller.h"

#include "documentformat.h"
#include "fileoperations.h"
#include "formatregistry.h"

#include <StorageKit/File.h>
#include <StorageKit/FileDialog.h>
#include <StorageKit/FileInfo.h>

#include <QFileInfo>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <limits>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// True for a local file in the folder at `folder`.
bool isIn(const QUrl &url, const QString &folder) {
  return url.isLocalFile() && QFileInfo(url.toLocalFile()).canonicalPath() ==
                                  QFileInfo(folder).canonicalFilePath();
}

void releaseGrants(const QList<QUrl> &urls) {
  if (urls.isEmpty()) {
    return;
  }
  std::ignore = QtConcurrent::run([urls] {
    for (const QUrl &url : urls) {
      StorageKit::FileDialog::releaseGrant(url);
    }
  });
}

} // namespace

ImportController::ImportController(QObject *parent)
    : QObject(parent), m_cancel(std::make_shared<std::atomic_bool>(false)) {}

ImportController::~ImportController() { *m_cancel = true; }

Workspace *ImportController::workspace() const { return m_workspace; }

void ImportController::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::repositoryChanged, this,
            &ImportController::followRepository);
  }
  Q_EMIT workspaceChanged();
}

AppConfiguration *ImportController::configuration() const {
  return m_configuration;
}

void ImportController::setConfiguration(AppConfiguration *configuration) {
  if (configuration == m_configuration) {
    return;
  }
  m_configuration = configuration;
  Q_EMIT configurationChanged();
}

FormatViews *ImportController::formats() const { return m_formats; }

void ImportController::setFormats(FormatViews *formats) {
  if (formats == m_formats) {
    return;
  }
  m_formats = formats;
  Q_EMIT formatsChanged();
}

bool ImportController::running() const { return m_running; }

QString ImportController::current() const { return m_current; }

int ImportController::currentNumber() const { return m_currentNumber; }

int ImportController::fileCount() const { return m_fileCount; }

QStringList ImportController::largeFiles() const { return m_largeFiles; }

void ImportController::pickFiles() {
  StorageKit::FileDialog::getOpenFileUrls().then(
      this, [this](const QList<QUrl> &urls) {
        if (m_workspace) {
          start(urls, m_workspace->folder(), true);
        }
      });
}

void ImportController::importUrls(const QList<QUrl> &urls,
                                  const QString &folder) {
  start(urls, folder, false);
}

void ImportController::importLargeFiles(bool imported) {
  if (m_largeFiles.isEmpty()) {
    return;
  }
  m_largeFiles.clear();
  Q_EMIT largeFilesChanged();
  if (imported) {
    for (Source &source : m_queue) {
      source.large = source.size > largeFileSize;
    }
  } else {
    m_fileCount -= static_cast<int>(m_queue.removeIf([](const Source &source) {
      return source.size > largeFileSize && !source.large;
    }));
    Q_EMIT progressChanged();
  }
  copyNext();
}

void ImportController::cancel() {
  if (!m_running) {
    return;
  }
  *m_cancel = true;
  // No copy runs while the question waits.
  if (!m_largeFiles.isEmpty()) {
    finish();
  }
}

void ImportController::start(const QList<QUrl> &urls, const QString &folder,
                             bool granted) {
  if (m_running || m_workspace == nullptr ||
      m_workspace->repositoryId().isEmpty() || urls.isEmpty()) {
    if (m_running) {
      Q_EMIT failed(tr("An import runs already"));
    }
    if (granted) {
      releaseGrants(urls);
    }
    return;
  }
  m_cancel = std::make_shared<std::atomic_bool>(false);
  m_repository = QUuid::fromString(m_workspace->repositoryId());
  m_root = m_workspace->repositoryUrl(m_repository);
  m_folder = folder;
  m_granted = granted ? urls : QList<QUrl>();
  m_queue.clear();
  m_imported.clear();
  m_errors.clear();
  m_running = true;
  Q_EMIT runningChanged();
  const QString target =
      pathIn(m_root.toLocalFile(), folder.isEmpty() ? u"."_s : folder);
  QtConcurrent::run([urls, target] {
    return sourcesOf(urls, target);
  }).then(this, [this](const QList<Source> &sources) { enqueue(sources); });
}

QList<ImportController::Source>
ImportController::sourcesOf(const QList<QUrl> &urls, const QString &target) {
  QList<Source> sources;
  sources.reserve(urls.size());
  for (const QUrl &url : urls) {
    if (isIn(url, target)) {
      continue;
    }
    const StorageKit::FileInfo info = StorageKit::File(url).fileInfo();
    sources.append({.url = url,
                    .name = info.exists() ? info.fileName() : url.fileName(),
                    .size = info.size(),
                    .large = false});
  }
  return sources;
}

void ImportController::enqueue(const QList<Source> &sources) {
  if (*m_cancel) {
    finish();
    return;
  }
  m_queue = sources;
  m_fileCount = static_cast<int>(m_queue.size());
  Q_EMIT progressChanged();
  QStringList large;
  for (const Source &source : sources) {
    if (source.size > largeFileSize) {
      large.append(source.name);
    }
  }
  if (large.isEmpty()) {
    copyNext();
  } else {
    ask(large);
  }
}

void ImportController::ask(const QStringList &names) {
  m_largeFiles = names;
  Q_EMIT largeFilesChanged();
  Q_EMIT largeFilesAsked();
}

void ImportController::copyNext() {
  if (*m_cancel || m_queue.isEmpty()) {
    finish();
    return;
  }
  const Source source = m_queue.takeFirst();
  m_current = source.name;
  ++m_currentNumber;
  Q_EMIT progressChanged();
  // IMP-04: a source with no size stops at the limit, and then the question
  // comes.
  const qint64 limit =
      source.large ? std::numeric_limits<qint64>::max() : largeFileSize;
  QtConcurrent::run(
      [root = m_root, folder = m_folder, url = source.url, cancel = m_cancel,
       limit] { return Importer(root).copy(url, folder, *cancel, limit); })
      .then(this, [this, source](
                      const std::expected<ImportedCopy, CopyError> &copied) {
        if (copied) {
          place(*copied);
          return;
        }
        switch (copied.error().stop) {
        case CopyStop::Cancelled:
          finish();
          return;
        case CopyStop::OverLimit: {
          Source large = source;
          large.size = largeFileSize + 1;
          m_queue.prepend(large);
          --m_currentNumber;
          ask({source.name});
          return;
        }
        case CopyStop::Failed:
          m_errors.append(copied.error().message);
          copyNext();
          return;
        }
      });
}

void ImportController::place(const ImportedCopy &copy) {
  if (m_workspace == nullptr) {
    Importer(m_root).discard(copy.temporary);
    finish();
    return;
  }
  m_workspace
      ->work<QString>(
          m_repository,
          [root = m_root, copy, cancel = m_cancel](
              DocumentWork &work) -> std::expected<QString, QString> {
            Importer importer(root);
            if (*cancel) {
              importer.discard(copy.temporary);
              return std::unexpected(QString());
            }
            auto placed = importer.place(copy.temporary, copy.fileName);
            if (placed) {
              work.written.append(*placed);
            }
            return placed;
          })
      .then(this, [this](const std::expected<QString, QString> &placed) {
        if (placed) {
          m_imported.append(*placed);
        } else if (!*m_cancel) {
          m_errors.append(placed.error());
        }
        copyNext();
      });
}

void ImportController::finish() {
  if (!m_running) {
    return;
  }
  releaseGrants(std::exchange(m_granted, {}));
  const bool opens = m_fileCount == 1 && m_imported.size() == 1 && !*m_cancel;
  m_queue.clear();
  if (!m_largeFiles.isEmpty()) {
    m_largeFiles.clear();
    Q_EMIT largeFilesChanged();
  }
  m_current.clear();
  m_currentNumber = 0;
  m_fileCount = 0;
  Q_EMIT progressChanged();
  m_running = false;
  Q_EMIT runningChanged();
  if (!m_errors.isEmpty()) {
    Q_EMIT failed(m_errors.join(u'\n'));
  }
  if (!m_imported.isEmpty() && m_workspace != nullptr) {
    announce(opens);
  }
}

void ImportController::announce(bool opens) {
  const FormatRegistry &registry = m_workspace->formats();
  const qsizetype hidden =
      m_configuration && m_configuration->showsOtherFiles()
          ? 0
          : std::ranges::count_if(m_imported, [&registry](const QString &path) {
              return registry.formatOf(nameOf(path)) == nullptr;
            });
  QString notice = m_imported.size() == 1
                       ? tr("Imported %1.").arg(nameOf(m_imported.constFirst()))
                       : tr("Imported %1 files.").arg(m_imported.size());
  if (hidden > 0) {
    notice += u' ' + tr("A file of a type with no format shows in the list "
                        "only with the switch \"Files of other types\" of "
                        "the settings.");
  }
  Q_EMIT notified(notice);
  const DocumentFormat *format =
      registry.formatOf(nameOf(m_imported.constFirst()));
  if (opens && format != nullptr && m_formats &&
      !m_formats->viewOf(format->id()).view.isEmpty()) {
    m_workspace->openDocument(m_imported.constFirst(), {});
  }
}

void ImportController::followRepository() {
  if (m_running && m_workspace &&
      QUuid::fromString(m_workspace->repositoryId()) != m_repository) {
    cancel();
  }
}
