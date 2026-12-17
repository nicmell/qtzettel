#pragma once

#include "appconfiguration.h"
#include "filestore.h"
#include "workspace.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <variant>

// The writes of one load of a document: the stamp of the last one, and the
// stamps that the writes of the load replaced. Only the tasks of
// Workspace::work() touch it, on the worker thread.
class SaveChain {
public:
  // The stamp that a write over `known` checks: the last write, when a write
  // of the load replaced `known`.
  [[nodiscard]] FileStamp baseOf(const FileStamp &known) const;
  // Takes a write over `base` that made `written`.
  void wrote(const FileStamp &base, const FileStamp &written);

private:
  std::optional<FileStamp> m_latest;
  QList<FileStamp> m_older;
};

// A file as far as a saver knows: its stamp and its bytes, after its read or
// the last save that wrote it.
struct SavedFile {
  // The repository of the file, which need not be the open one.
  QUuid repository;
  QString path;
  FileStamp stamp;
  QByteArray bytes;
};

// Saves the document of its owner with Workspace::work(): after the pause of
// the automatic save, before the workspace changes the document, when the app
// is no longer active, and on request.
class DocumentSaver : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("A view makes its saver")
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")

public:
  enum class State {
    // The file holds the content of the owner.
    Clean,
    Changed,
    Saving,
    // NOTE-19: the document changed outside the app, and the last save went
    // to a conflict copy.
    Conflict,
    // The last save failed.
    Error,
  };
  Q_ENUM(State)

  using Saved = std::variant<FileStamp, ConflictCopy>;

  explicit DocumentSaver(QObject *parent = nullptr);

  void setWorkspace(Workspace *workspace);
  void setConfiguration(AppConfiguration *configuration);
  // The bytes to save, or none when the owner cannot keep its content. After
  // the call, a change of the content is a new one.
  void setBytes(std::function<std::optional<QByteArray>()> bytes);
  // True while an input is open, such as the text of an input method. The
  // automatic save waits for its end.
  void setInputOpen(std::function<bool()> inputOpen);
  // Ends an input that is open. Each save but the automatic one calls it.
  void setEndInput(std::function<void()> endInput);

  // From here, the saver saves `file`, the document of
  // Workspace::documentLoad() `load`, whose writes `chain` holds. It saves
  // nothing for an empty path.
  void setDocument(int load, const SavedFile &file,
                   std::shared_ptr<SaveChain> chain);
  // The owner took a read of its document, which holds `bytes`.
  void takeRead(const FileStamp &stamp, const QByteArray &bytes);
  // The owner changed its content. `modified` is false when the content went
  // back to the one of the last save.
  void changed(bool modified);

  [[nodiscard]] State state() const;
  [[nodiscard]] int load() const;
  // The document, and not its conflict copy.
  [[nodiscard]] const SavedFile &file() const;
  // NOTE-20: the conflict copy that took the saves, or an empty path.
  [[nodiscard]] QString conflictCopy() const;
  [[nodiscard]] bool isSaving() const;

  // Ends the input, and saves a change now.
  void save();

Q_SIGNALS:
  void stateChanged();
  void conflictCopyChanged();
  // The last save on its way came back. `wrote` is true when a save since the
  // last settled() wrote the document.
  void settled(bool wrote);
  // NOTE-20: a save went to a conflict copy, which the message names. The
  // messages of a document that the workspace no longer shows go to
  // Workspace::notified and Workspace::failed.
  void notified(const QString &message);
  void failed(const QString &message);

private:
  void send();
  void autoSave();
  void documentChanged();
  void take(const SavedFile &sent, int load,
            const std::expected<Saved, QString> &result);
  // A result of a save of the document that the saver holds.
  void takeOwn(const SavedFile &sent, int load,
               const std::expected<Saved, QString> &result);
  // A message about a save of load `load`. When the workspace shows another
  // document, the view of the owner may be gone from the window, and the
  // message goes to the workspace.
  void tell(int load, const QString &message);
  void fail(int load, const QString &message);
  [[nodiscard]] State stateFor() const;
  void updateState();

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  std::function<std::optional<QByteArray>()> m_bytes;
  std::function<bool()> m_inputOpen;
  std::function<void()> m_endInput;
  QTimer m_autoSave;
  int m_load = -1;
  SavedFile m_file;
  std::shared_ptr<SaveChain> m_chain = std::make_shared<SaveChain>();
  State m_state = State::Clean;
  bool m_modified = false;
  bool m_failed = false;
  // The saves on their way, and the bytes of the last one.
  int m_saving = 0;
  QByteArray m_sentBytes;
  // A save since the last settled() wrote the document.
  bool m_wrote = false;
  // NOTE-20: the conflict copy that got the bytes of a save. It takes each
  // later save, so that a change that the owner made while that save was on
  // its way goes to the copy too.
  std::optional<SavedFile> m_copy;
};
