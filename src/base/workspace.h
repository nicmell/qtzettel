#pragma once

#include "apppaths.h"
#include "clock.h"
#include "documentindex.h"
#include "filestore.h"
#include "formatregistry.h"
#include "keymanager.h"
#include "knownhosts.h"
#include "linkresolver.h"
#include "localstate.h"
#include "recyclebin.h"
#include "repository.h"
#include "repositoryconfig.h"
#include "syncservice.h"
#include "textfile.h"

#include <QDateTime>
#include <QFuture>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QUrl>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <variant>

class FormatViews;

struct WorkerState;
struct SecondPass;

// A folder, or a file that is not a note, in a folder of a repository.
struct FolderEntry {
  QString path;
  QString name;
  QDateTime modified;
};

// The folders, the notes and the other files of one folder. Each list is in
// the order of the notes list.
struct FolderContent {
  QList<FolderEntry> folders;
  QList<IndexedDocument> notes;
  QList<FolderEntry> files;
};

// NAV-04 and NAV-14: notes and folders of the open repository that go to a
// folder of a repository.
struct Transfer {
  enum class Mode {
    Copy,
    Move,
  };

  QStringList paths;
  QUuid repository;
  QString folder;
  Mode mode = Mode::Copy;
};

// A document that the user asks for.
struct NewDocument {
  QString formatId;
  QString folder;
  // Empty: a name from the clock.
  QString title;
};

// What an action changed in the open repository.
struct NotesChange {
  // A new note to open.
  QString created;
  QList<PathChange> moved;
  // Paths that are no longer in the repository.
  QStringList removed;
  // The open note, when the action changed its file.
  QString changed;
};

// What the worker holds after a change of the open repository or of the list
// of repositories, and the error of the change. The main thread takes it also
// after an error, so that a retry works.
struct WorkerView {
  // Null when no repository is open.
  Repository open;
  QList<Repository> repositories;
  std::optional<QUuid> start;
  // True when the change opened the open repository again, so that its index
  // follows new settings.
  bool reopened = false;
  // REPO-06 and GEN-10: a note to open at start.
  QString note;
  QString error;
};

// What the form of a repository edits: its properties, and the keys of
// REPO-13 in its configuration.
struct RepositorySettings {
  // Null for a new repository.
  QUuid id;
  QString title;
  RepositoryProperties properties;
  QString uidRegex;
  QStringList excludedPaths;
  QStringList excludedTags;
};

// The value of an attribute: of "tags", of "authors", or of a key of the
// frontmatter.
struct AttributeValue {
  QString attribute;
  QString value;

  friend bool operator==(const AttributeValue &,
                         const AttributeValue &) = default;
};

// NAV-24: what the attributes section of the sidebar shows.
struct AttributeContent {
  QList<TagCount> tags;
  QList<NoteName> authors;
  // The values of each key that the user added, in the order of the keys.
  QList<NoteAttribute> properties;
};

// A search of the notes of the open repository.
struct NoteSearch {
  // The text that the user typed. It can be empty when `filters` has a term.
  QString text;
  // SRCH-05: terms that each result has, besides the terms of the text.
  QList<SearchTerm> filters;
  // SRCH-06: the folder whose notes and subfolders the search reads. Empty:
  // the whole repository.
  QString folder;
  DocumentOrder order;
};

// What a task of a format uses on the worker thread.
struct DocumentWork {
  FileStore *files = nullptr;
  // The configuration of the repository, or the error of its file.
  const std::expected<RepositoryConfig, QString> *config = nullptr;
  const Repository *repository = nullptr;
  // Null when the repository of the task is not the open one.
  DocumentIndex *index = nullptr;
  LocalState *state = nullptr;
  // The task puts the path of each file that it wrote here.
  QStringList written;
};

// The open repository with its current folder, and the open note. All file and
// database work runs in order on one worker thread, which makes, uses and
// destroys the registry, the store, the index, the local state and the bin.
// Each change of the notes updates the store, the index and the local state
// together.
class Workspace : public QObject, public SyncHost {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("main.cpp makes the workspace")
  Q_PROPERTY(QString repositoryId READ repositoryId WRITE setRepositoryId NOTIFY
                 repositoryChanged FINAL)
  Q_PROPERTY(QString repositoryTitle READ repositoryTitle NOTIFY
                 repositoryChanged FINAL)
  Q_PROPERTY(int binExpiryDays READ binExpiryDays WRITE setBinExpiryDays NOTIFY
                 binExpiryDaysChanged FINAL)
  Q_PROPERTY(int maxBinExpiryDays READ maxBinExpiryDays CONSTANT FINAL)
  Q_PROPERTY(QString startRepositoryId READ startRepositoryId WRITE
                 setStartRepositoryId NOTIFY repositoriesChanged FINAL)
  Q_PROPERTY(
      QString folder READ folder WRITE setFolder NOTIFY folderChanged FINAL)
  Q_PROPERTY(QString documentPath READ documentPath WRITE setDocumentPath NOTIFY
                 documentChanged FINAL)
  Q_PROPERTY(
      QString documentTitle READ documentTitle NOTIFY documentChanged FINAL)
  // The ID of the format of the open document, or an empty ID.
  Q_PROPERTY(
      QString documentFormat READ documentFormat NOTIFY documentChanged FINAL)
  // The fragment of the link that opened the document, such as a heading, or
  // an empty text.
  Q_PROPERTY(QString documentFragment READ documentFragment NOTIFY
                 documentFragmentChanged FINAL)
  // PDF-11: the number of the documents of the open repository whose facts
  // the second pass reads, while it runs. README.md, "Second pass".
  Q_PROPERTY(
      int pendingFiles READ pendingFiles NOTIFY pendingFilesChanged FINAL)

public:
  // Opens a repository of `dataFolder`: the start repository, or else the
  // first one. Makes the first repository when the folder has none.
  // `formats` outlives the workspace.
  Workspace(const QString &dataFolder, const FormatRegistry &formats,
            Clock clock, QObject *parent = nullptr);
  ~Workspace() override;
  Q_DISABLE_COPY_MOVE(Workspace)

  // The formats of the app.
  [[nodiscard]] const FormatRegistry &formats() const;
  // The views of the formats, which outlive the workspace. With them, an open
  // of a document of a format with no view goes to openOutside(). With none,
  // each document opens in the app.
  void setViews(const FormatViews *views);

  // Empty while no repository is open. A new ID opens that repository at its
  // root, with no note open.
  [[nodiscard]] QString repositoryId() const;
  void setRepositoryId(const QString &id);
  [[nodiscard]] QString repositoryTitle() const;
  // BIN-02, for the open repository.
  [[nodiscard]] int binExpiryDays() const;
  void setBinExpiryDays(int days);
  [[nodiscard]] static int maxBinExpiryDays();
  [[nodiscard]] const QList<Repository> &repositories() const;
  // REPO-06: empty when the app opens the last opened note.
  [[nodiscard]] QString startRepositoryId() const;
  void setStartRepositoryId(const QString &id);
  // Relative to the root of the repository, and empty for the root.
  [[nodiscard]] QString folder() const;
  void setFolder(const QString &folder);
  // Empty while no document is open. The new document shows when the read of
  // its index row ends, and an empty path closes the document.
  [[nodiscard]] QString documentPath() const;
  void setDocumentPath(const QString &path);
  // Opens the file at `path` in the app of the system. It records no open and
  // leaves the open document as it is.
  void openOutside(const QString &path);
  [[nodiscard]] QString documentTitle() const;
  [[nodiscard]] QString documentFormat() const;
  // LINK-06: opens the document at `path` as setDocumentPath() does. An open
  // of the open document asks its view for `fragment` alone.
  void openDocument(const QString &path, const QString &fragment);
  // Each open and each close sets it. A view reads it at each new
  // documentLoad().
  [[nodiscard]] QString documentFragment() const;
  [[nodiscard]] int pendingFiles() const;
  // The number of the open that shows the open document. Each open and each
  // close gives a new number. A read again, a save, a rename or a move keeps
  // it.
  [[nodiscard]] int documentLoad() const;
  // The view did not read the document of the open `load`: the document
  // before that open comes back, with its number.
  void cancelOpen(int load);

  // The time of the clock of the workspace.
  [[nodiscard]] QDateTime now() const;

  // The file at `path` of the open repository.
  [[nodiscard]] QUrl fileUrl(const QString &path) const;
  // D2: the folder of a repository.
  [[nodiscard]] QUrl repositoryUrl(QUuid id) const;
  // The file name of a new document of `formatId` with `title` in the open
  // repository, before the number that makes it free in its folder.
  [[nodiscard]] QString newFileName(const QString &formatId,
                                    const QString &title) const;

  // NAV-12: reads the files of the repository again.
  void refresh();
  // NOTE-04 and Q-06: makes the document, and opens it. A document with no
  // title takes a name from the clock, in the date format of the repository
  // or in yyyyMMddHHmmss.
  void createDocument(const NewDocument &document);
  // LINK-15: writes `bytes` under `fileName`, or under the next free name, and
  // leaves the open document open. Gives the path of the new file.
  [[nodiscard]] QFuture<std::expected<QString, QString>>
  addFile(const QString &folder, const QString &fileName,
          const QByteArray &bytes);
  void makeFolder(const QString &name);
  void rename(const Renaming &renaming);
  // NAV-15
  void moveToBin(const QStringList &paths);
  // NAV-16: sets or clears `mark` in each note.
  void setMark(const QStringList &paths, Mark mark, bool marked);
  void transfer(const Transfer &transfer);
  void restore(QUuid item);
  void deleteForever(QUuid item);

  // REPO-02
  void createRepositoryAtOnce();
  // REPO-05
  void setRepositoryHidden(QUuid id, bool hidden);
  // Moves the repository by `offset` places in the list.
  void moveRepository(QUuid id, int offset);
  // Makes the repository when its ID is null. Opens the open repository
  // again, so that its index follows the new settings. The error goes to the
  // future only.
  [[nodiscard]] QFuture<std::expected<void, QString>>
  saveRepository(const RepositorySettings &settings);
  // NAV-24: SearchController answers it.
  void requestSearch(const AttributeValue &value);
  // Adds the repository `title` with the folder of `id`, which a clone made.
  // A failure removes the folder.
  QFuture<std::expected<void, QString>> addRepository(const QString &title,
                                                      QUuid id);
  QFuture<std::expected<void, QString>> saveSync(QUuid id,
                                                 const SyncSettings &sync);
  // For tests: runs `task` on the worker thread, after the work before it.
  void runOnWorker(std::function<void()> task);
  // Runs `task` on the worker thread, after the work before it. The error is
  // the one of the repository, when it does not open. After a task that wrote
  // a file, the index reads each written file, and `documentSaved` and
  // `documentsChanged` come before the answer.
  template <typename Result>
  QFuture<std::expected<Result, QString>>
  work(QUuid repository,
       std::function<std::expected<Result, QString>(DocumentWork &)> task) {
    auto result = std::make_shared<std::expected<Result, QString>>(
        std::unexpected(QString()));
    auto run = std::make_shared<
        std::function<std::expected<Result, QString>(DocumentWork &)>>(
        std::move(task));
    return queueWork(
               repository,
               [run, result](DocumentWork &work) { *result = (*run)(work); })
        .then([result](const std::expected<void, QString> &opened)
                  -> std::expected<Result, QString> {
          if (!opened) {
            return std::unexpected(opened.error());
          }
          return std::move(*result);
        });
  }
  // The same with the data folder of the app, for data of no repository.
  template <typename Result>
  QFuture<std::expected<Result, QString>> appWork(
      std::function<std::expected<Result, QString>(const AppPaths &)> task) {
    auto result = std::make_shared<std::expected<Result, QString>>(
        std::unexpected(QString()));
    auto run = std::make_shared<
        std::function<std::expected<Result, QString>(const AppPaths &)>>(
        std::move(task));
    return queueAppWork([run, result](const AppPaths &paths) {
             *result = (*run)(paths);
           })
        .then([result] { return std::move(*result); });
  }
  // A close of the window: an editor saves its text now.
  void leaveDocument();

  // The editor saves, and the future ends after its save.
  QFuture<void> beforeSync(QUuid repository) override;
  // SYNC-11: reads the changed notes of the open repository again.
  void afterSync(QUuid repository, const QStringList &changed) override;

  [[nodiscard]] QFuture<std::expected<FolderContent, QString>>
  listFolder(const QString &folder, DocumentOrder order);
  [[nodiscard]] QFuture<std::expected<RepositorySettings, QString>>
  repositorySettings(QUuid id);
  // The tags, the authors and the values of `keys` in the open repository.
  [[nodiscard]] QFuture<std::expected<AttributeContent, QString>>
  attributes(const QStringList &keys);
  // At most `count` documents, the document opened last first. The opens of
  // documents that are gone do not count.
  [[nodiscard]] QFuture<std::expected<QList<IndexedDocument>, QString>>
  recentNotes(int count);
  [[nodiscard]] QFuture<std::expected<QList<IndexedDocument>, QString>>
  bookmarkedNotes();
  // LINK-14: the other notes with a link to the note at `path`.
  [[nodiscard]] QFuture<std::expected<QList<IndexedDocument>, QString>>
  backlinks(const QString &path);
  [[nodiscard]] QFuture<std::expected<QList<BinItem>, QString>> binItems();
  // Each note of the open repository.
  [[nodiscard]] QFuture<std::expected<QList<IndexedDocument>, QString>>
  allNotes();
  // KEY-01 to KEY-03: the SSH keys of the key manager. A change gives the
  // new list.
  [[nodiscard]] QFuture<std::expected<QList<SshKey>, QString>> sshKeys();
  QFuture<std::expected<QList<SshKey>, QString>> addSshKey(const SshKey &key);
  QFuture<std::expected<QList<SshKey>, QString>> removeSshKey(QUuid id);
  // D20: the known hosts. A change gives the new list.
  [[nodiscard]] QFuture<std::expected<QList<HostKey>, QString>> knownHosts();
  QFuture<std::expected<QList<HostKey>, QString>>
  removeKnownHost(const QString &host);
  // SRCH-02: the notes that meet `search`, or the error of its query.
  [[nodiscard]] QFuture<std::expected<QList<SearchResult>, QString>>
  search(const NoteSearch &search);
  // Each folder of `repository`, with the root as an empty path.
  [[nodiscard]] QFuture<std::expected<QStringList, QString>>
  foldersOf(QUuid repository);

Q_SIGNALS:
  // The open document is about to close, or its file to change. An editor
  // saves its text now, so that the worker saves it first.
  void aboutToChangeDocument();
  void repositoryChanged();
  void binExpiryDaysChanged();
  void repositoriesChanged();
  void folderChanged();
  // The open document changed: a new documentLoad() for another document or a
  // close, the same one when its path or its file changed.
  void documentChanged();
  // The documents or the folders of the open repository changed: the
  // documents at `paths`, or anything for no path. LST-07: a model keeps its
  // rows for a change with paths.
  void documentsChanged(const QStringList &paths);
  // The open document shows `fragment`, which a link asked for.
  void fragmentRequested(const QString &fragment);
  void documentFragmentChanged();
  void pendingFilesChanged();
  void binChanged();
  void failed(const QString &message);
  // A message that is not an error.
  void notified(const QString &message);
  // The value of an attribute that the user asked to search for.
  void searchRequested(const QString &attribute, const QString &value);
  // NAV-12: the user asked to read the files again.
  void refreshRequested();
  // The editor saved a document of `repository`.
  void documentSaved(QUuid repository);

private:
  QFuture<std::expected<void, QString>>
  queueWork(QUuid repository, std::function<void(DocumentWork &)> task);
  QFuture<void> queueAppWork(std::function<void(const AppPaths &)> task);
  void start();
  // Also drops the answers of the opens on their way.
  void closeDocument();
  void open(const QString &path, const QString &fragment);
  [[nodiscard]] bool opensOutside(const QString &path) const;
  void setDocumentFragment(const QString &fragment);
  void reloadDocument(const QString &path);
  void finish(const std::expected<NotesChange, QString> &change);
  void show(const WorkerView &view);
  // Shows `view`, and gives its error to the caller only.
  std::expected<void, QString> showAndReport(const WorkerView &shown);
  // PDF-11: starts the second pass in the open repository, if it does not
  // run. README.md, "Second pass".
  void readPending();
  void readNextPending(const std::shared_ptr<SecondPass> &pass);
  void readPendingFacts(const std::shared_ptr<SecondPass> &pass,
                        const PendingDocument &document);
  void writePendingFacts(const std::shared_ptr<SecondPass> &pass,
                         const PendingFacts &facts);
  void stopPending();
  void setPendingFiles(int count);

  AppPaths m_paths;
  const FormatRegistry *m_formats;
  Clock m_clock;
  // Only the tasks of m_pool use it.
  std::unique_ptr<WorkerState> m_state;
  QThreadPool m_pool;
  QList<Repository> m_repositories;
  std::optional<QUuid> m_startRepository;
  Repository m_repository;
  QString m_folder;
  QString m_documentPath;
  QString m_documentTitle;
  QString m_documentFormat;
  QString m_documentFragment;
  const FormatViews *m_views = nullptr;
  // The number of the last open or close. An open with an older number is
  // dropped.
  int m_documentRequest = 0;
  // The number of the open or the close that m_documentPath comes from.
  int m_documentLoad = 0;
  // The last open waits for the worker.
  bool m_documentOpening = false;
  // The document before the last open, for cancelOpen().
  QString m_pathBeforeOpen;
  int m_loadBeforeOpen = 0;
  // The run of the second pass, or null.
  std::shared_ptr<SecondPass> m_pass;
  // The runs that stopped while their read ran.
  QList<std::shared_ptr<SecondPass>> m_stoppedPasses;
  int m_pendingFiles = 0;
};
