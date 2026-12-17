#include "documentsaver.h"

#include <QCoreApplication>
#include <QGuiApplication>

#include <chrono>
#include <utility>

namespace {

using Saved = DocumentSaver::Saved;

// Writes `sent` over the stamp that `chain` gives it.
std::expected<Saved, QString> saveOn(DocumentWork &work, const SavedFile &sent,
                                     SaveChain &chain) {
  const FileStamp base = chain.baseOf(sent.stamp);
  auto saved = work.files->save(sent.path, sent.bytes, base);
  if (saved) {
    // The index reads the document also after a conflict: another app changed
    // it.
    work.written.append(sent.path);
    if (const auto *written = std::get_if<FileStamp>(&*saved)) {
      chain.wrote(base, *written);
    } else {
      work.written.append(std::get<ConflictCopy>(*saved).path);
    }
  }
  return saved;
}

QString conflictMessage(const QString &path, const QString &copy) {
  return DocumentSaver::tr(
             "%1 changed outside the app, so your text went to %2")
      .arg(path, copy);
}

} // namespace

FileStamp SaveChain::baseOf(const FileStamp &known) const {
  if (m_latest && (known == *m_latest || m_older.contains(known))) {
    return *m_latest;
  }
  return known;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void SaveChain::wrote(const FileStamp &base, const FileStamp &written) {
  if (!m_older.contains(base)) {
    m_older.append(base);
  }
  m_latest = written;
}

DocumentSaver::DocumentSaver(QObject *parent) : QObject(parent) {
  m_autoSave.setSingleShot(true);
  connect(&m_autoSave, &QTimer::timeout, this, &DocumentSaver::autoSave);
  // EDIT-04
  if (const auto *app =
          qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
    connect(app, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
              if (state != Qt::ApplicationActive) {
                save();
              }
            });
  }
}

void DocumentSaver::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::aboutToChangeDocument, this,
            &DocumentSaver::save);
    connect(m_workspace, &Workspace::documentChanged, this,
            &DocumentSaver::documentChanged);
  }
}

void DocumentSaver::setConfiguration(AppConfiguration *configuration) {
  m_configuration = configuration;
}

void DocumentSaver::setBytes(std::function<std::optional<QByteArray>()> bytes) {
  m_bytes = std::move(bytes);
}

void DocumentSaver::setInputOpen(std::function<bool()> inputOpen) {
  m_inputOpen = std::move(inputOpen);
}

void DocumentSaver::setEndInput(std::function<void()> endInput) {
  m_endInput = std::move(endInput);
}

void DocumentSaver::setDocument(int load, const SavedFile &file,
                                std::shared_ptr<SaveChain> chain) {
  m_autoSave.stop();
  m_load = load;
  m_file = file;
  m_chain = std::move(chain);
  m_saving = 0;
  m_sentBytes.clear();
  m_wrote = false;
  m_failed = false;
  m_modified = false;
  if (m_copy) {
    m_copy.reset();
    Q_EMIT conflictCopyChanged();
  }
  updateState();
}

void DocumentSaver::takeRead(const FileStamp &stamp, const QByteArray &bytes) {
  m_file.stamp = stamp;
  m_file.bytes = bytes;
}

void DocumentSaver::changed(bool modified) {
  if (m_file.path.isEmpty()) {
    return;
  }
  // After a failed save, the file holds neither content.
  m_modified = modified || m_failed;
  if (m_modified && m_configuration && m_configuration->autoSave()) {
    m_autoSave.start(
        std::chrono::milliseconds(m_configuration->autoSavePause()));
  }
  updateState();
}

DocumentSaver::State DocumentSaver::state() const { return m_state; }

int DocumentSaver::load() const { return m_load; }

const SavedFile &DocumentSaver::file() const { return m_file; }

QString DocumentSaver::conflictCopy() const {
  return m_copy ? m_copy->path : QString();
}

bool DocumentSaver::isSaving() const { return m_saving > 0; }

void DocumentSaver::save() {
  if (m_endInput) {
    m_endInput();
  }
  send();
}

void DocumentSaver::send() {
  if (!m_workspace || m_file.path.isEmpty() || !m_bytes) {
    return;
  }
  m_autoSave.stop();
  const std::optional<QByteArray> bytes = m_bytes();
  if (!bytes) {
    return;
  }
  m_modified = false;
  const SavedFile &target = m_copy ? *m_copy : m_file;
  if (*bytes == (m_saving > 0 ? m_sentBytes : target.bytes)) {
    updateState();
    return;
  }
  ++m_saving;
  m_sentBytes = *bytes;
  updateState();
  SavedFile sent = target;
  sent.bytes = *bytes;
  m_workspace
      ->work<Saved>(sent.repository,
                    [sent, chain = m_chain](DocumentWork &work) {
                      return saveOn(work, sent, *chain);
                    })
      .then(m_workspace.data(),
            [saver = QPointer(this), workspace = m_workspace.data(), sent,
             load = m_load](const std::expected<Saved, QString> &result) {
              if (saver) {
                saver->take(sent, load, result);
                return;
              }
              // The owner is gone.
              if (!result) {
                Q_EMIT workspace->failed(result.error());
              } else if (const auto *copy =
                             std::get_if<ConflictCopy>(&*result)) {
                Q_EMIT workspace->notified(
                    conflictMessage(sent.path, copy->path));
              }
            });
}

void DocumentSaver::autoSave() {
  if (!m_configuration || !m_configuration->autoSave()) {
    return;
  }
  if (m_inputOpen && m_inputOpen()) {
    m_autoSave.start();
    return;
  }
  send();
}

void DocumentSaver::documentChanged() {
  // A read again, a save, a rename or a move.
  if (m_workspace->documentLoad() == m_load) {
    m_file.path = m_workspace->documentPath();
    return;
  }
  // The change that the owner made after aboutToChangeDocument.
  save();
}

void DocumentSaver::take(const SavedFile &sent, int load,
                         const std::expected<Saved, QString> &result) {
  const auto *copy = result ? std::get_if<ConflictCopy>(&*result) : nullptr;
  // Also for a document that the owner left, which shows no conflict.
  if (copy != nullptr) {
    tell(load, conflictMessage(sent.path, copy->path));
  }
  if (load != m_load) {
    if (!result) {
      fail(load, result.error());
    }
    return;
  }
  --m_saving;
  takeOwn(sent, load, result);
  // The change that the owner made while a save that went to a conflict copy
  // was on its way.
  if (m_copy && m_saving == 0) {
    send();
  }
  if (m_saving == 0) {
    Q_EMIT settled(std::exchange(m_wrote, false));
  }
  updateState();
}

void DocumentSaver::takeOwn(const SavedFile &sent, int load,
                            const std::expected<Saved, QString> &result) {
  if (!result) {
    m_failed = true;
    fail(load, result.error());
    if (m_saving == 0) {
      m_modified = true;
    }
    return;
  }
  if (const auto *copy = std::get_if<ConflictCopy>(&*result)) {
    m_copy = SavedFile{.repository = sent.repository,
                       .path = copy->path,
                       .stamp = copy->stamp,
                       .bytes = sent.bytes};
    Q_EMIT conflictCopyChanged();
    return;
  }
  m_failed = false;
  SavedFile &saved = m_copy && sent.path == m_copy->path ? *m_copy : m_file;
  m_wrote = m_wrote || &saved == &m_file;
  saved.bytes = sent.bytes;
  // A save on its way starts from the stamp that it knows, and the chain
  // gives it the stamp of the save before it.
  if (m_saving == 0) {
    saved.stamp = std::get<FileStamp>(*result);
  }
}

void DocumentSaver::tell(int load, const QString &message) {
  if (m_workspace && m_workspace->documentLoad() != load) {
    Q_EMIT m_workspace->notified(message);
    return;
  }
  Q_EMIT notified(message);
}

void DocumentSaver::fail(int load, const QString &message) {
  if (m_workspace && m_workspace->documentLoad() != load) {
    Q_EMIT m_workspace->failed(message);
    return;
  }
  Q_EMIT failed(message);
}

DocumentSaver::State DocumentSaver::stateFor() const {
  if (m_copy) {
    return State::Conflict;
  }
  if (m_saving > 0) {
    return State::Saving;
  }
  if (m_failed) {
    return State::Error;
  }
  return !m_file.path.isEmpty() && m_modified ? State::Changed : State::Clean;
}

void DocumentSaver::updateState() {
  if (const State state = stateFor(); state != m_state) {
    m_state = state;
    Q_EMIT stateChanged();
  }
}
