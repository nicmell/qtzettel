#include "appconfiguration.h"
#include "appdata.h"
#include "apppaths.h"
#include "documentformat.h"
#include "editorcontroller.h"
#include "formatregistry.h"
#include "gitlibrary.h"
#include "gitrepository.h"
#include "gittesting.h"
#include "noteformats.h"
#include "notesession.h"
#include "secretstore.h"
#include "synccontroller.h"
#include "syncservice.h"
#include "testhelpers.h"
#include "timer.h"
#include "workspace.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QFuture>
#include <QMetaObject>
#include <QPromise>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSemaphore>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QUrl>
#include <QUuid>

#include <git2/oid.h>
#include <git2/refs.h>
#include <git2/repository.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <expected>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// A timer that the test fires.
class FakeTimer final : public Timer {
public:
  FakeTimer() = default;
  ~FakeTimer() override = default;
  Q_DISABLE_COPY_MOVE(FakeTimer)

  void start(std::chrono::milliseconds interval,
             std::function<void()> action) override {
    m_interval = interval;
    m_action = std::move(action);
    m_active = true;
  }
  void stop() override { m_active = false; }

  [[nodiscard]] bool isActive() const { return m_active; }
  [[nodiscard]] std::chrono::milliseconds interval() const {
    return m_interval;
  }
  void fire() {
    m_active = false;
    const std::function<void()> action = m_action;
    action();
  }

private:
  std::chrono::milliseconds m_interval{0};
  std::function<void()> m_action;
  bool m_active = false;
};

// The timers that a service made. The service owns them.
class FakeTimers {
public:
  [[nodiscard]] TimerFactory factory() {
    return [this] {
      auto timer = std::make_unique<FakeTimer>();
      m_timers.push_back(timer.get());
      return timer;
    };
  }

  // The active timer with `interval`, or none.
  [[nodiscard]] FakeTimer *active(std::chrono::milliseconds interval) const {
    const auto found =
        std::ranges::find_if(m_timers, [interval](const FakeTimer *timer) {
          return timer->isActive() && timer->interval() == interval;
        });
    return found == m_timers.end() ? nullptr : *found;
  }

private:
  std::vector<FakeTimer *> m_timers;
};

// A host that counts the syncs. The first one can wait for the test.
class CountingHost final : public SyncHost {
public:
  CountingHost() = default;
  ~CountingHost() override = default;
  Q_DISABLE_COPY_MOVE(CountingHost)

  QFuture<void> beforeSync(QUuid) override {
    ++m_syncs;
    if (m_held) {
      return std::exchange(m_held, nullptr)->future();
    }
    return QtFuture::makeReadyVoidFuture();
  }
  void afterSync(QUuid, const QStringList &changed) override {
    m_changed.append(changed);
  }

  // The next sync waits until release().
  void hold() {
    m_held = std::make_shared<QPromise<void>>();
    m_held->start();
    m_holding = m_held;
  }
  void release() {
    if (m_holding) {
      m_holding->finish();
    }
  }

  [[nodiscard]] int syncs() const { return m_syncs; }
  [[nodiscard]] const QStringList &changed() const { return m_changed; }

private:
  int m_syncs = 0;
  QStringList m_changed;
  std::shared_ptr<QPromise<void>> m_held;
  std::shared_ptr<QPromise<void>> m_holding;
};

GitSyncOptions syncOptions() {
  return {.branch = {},
          .message = u"Sync"_s,
          .committer = {.name = u"Tester"_s, .email = u"tester@example.com"_s},
          .now = thursdayMorning()};
}

// The files of `folder` and of its subfolders, without the ones of .git.
QStringList filesIn(const QString &folder) {
  QStringList files;
  QDirIterator it(folder, QDir::Files | QDir::Hidden,
                  QDirIterator::Subdirectories);
  const QDir root(folder);
  while (it.hasNext()) {
    const QString path = root.relativeFilePath(it.next());
    if (!path.startsWith(u".git/"_s)) {
      files.append(path);
    }
  }
  files.sort();
  return files;
}

// The lock files under `folder`.
QStringList locksIn(const QString &folder) {
  QStringList locks;
  QDirIterator it(folder, {u"*.lock"_s}, QDir::Files | QDir::Hidden,
                  QDirIterator::Subdirectories);
  while (it.hasNext()) {
    locks.append(it.next());
  }
  return locks;
}

QStringList numberedNotes(int count) {
  QStringList names;
  names.reserve(count);
  for (int number = 1; number <= count; ++number) {
    names.append(u"n%1.md"_s.arg(number, 2, 10, u'0'));
  }
  return names;
}

bool isBusy(SyncState state) {
  return state == SyncState::Queued || state == SyncState::Running;
}

// A bare remote, a repository of an app data folder that syncs with it, and
// a second device.
class Remote {
public:
  [[nodiscard]] bool isValid() const {
    return m_folder.isValid() && m_data.isValid();
  }
  [[nodiscard]] QString url() const { return m_folder.filePath(u"remote"_s); }
  [[nodiscard]] const AppData &data() const { return m_data; }
  [[nodiscard]] const Repository &repository() const { return m_repository; }
  [[nodiscard]] QString folder() const {
    return m_data.filePath(m_repository, {});
  }

  // Makes the remote and the repository with `notes`, synced, with `sync` as
  // its settings and the remote as its URL.
  [[nodiscard]] std::expected<void, QString> make(const QStringList &notes,
                                                  SyncSettings sync = {}) {
    if (!makeBareRemote(url())) {
      return std::unexpected(u"No bare remote"_s);
    }
    auto repository = m_data.addRepository(u"Notes"_s);
    if (!repository) {
      return std::unexpected(repository.error());
    }
    sync.remoteUrl = url();
    sync.branch = u"main"_s;
    repository->sync = sync;
    m_repository = *repository;
    for (const QString &note : notes) {
      if (!m_data.put(m_repository, note, (u"# "_s + note + u'\n').toUtf8())) {
        return std::unexpected(u"Cannot write "_s + note);
      }
    }
    auto git =
        GitRepository::init(folder(), {.url = url(), .branch = u"main"_s});
    if (!git) {
      return std::unexpected(git.error());
    }
    const auto synced = git->sync(syncOptions(), {});
    if (!synced) {
      return std::unexpected(synced.error().message);
    }
    return {};
  }

  // A clone of the remote in the folder `name`.
  [[nodiscard]] std::expected<GitRepository, QString>
  device(const QString &name) const {
    return GitRepository::clone({.url = url(), .branch = {}},
                                m_folder.filePath(name), {});
  }
  [[nodiscard]] QString deviceFile(const QString &name,
                                   const QString &path) const {
    return m_folder.filePath(name + u'/' + path);
  }

  // The files of a new clone of the remote.
  [[nodiscard]] QStringList remoteFiles() const {
    static int checks = 0;
    const QString name = u"check%1"_s.arg(++checks);
    const auto cloned = device(name);
    if (!cloned) {
      return {cloned.error()};
    }
    return filesIn(m_folder.filePath(name));
  }

  // The commit of main of the remote, in hex.
  [[nodiscard]] QString head() const {
    git_repository *bare = nullptr;
    if (git_repository_open_bare(&bare, QFile::encodeName(url()).constData()) !=
        0) {
      return {};
    }
    git_oid id{};
    const int error = git_reference_name_to_id(&id, bare, "refs/heads/main");
    git_repository_free(bare);
    return error == 0 ? QString::fromLatin1(git_oid_tostr_s(&id)) : QString();
  }

private:
  QTemporaryDir m_folder;
  AppData m_data;
  Repository m_repository;
};

// The folders under `root` and `root` itself, read-only until the end of the
// scope, as a remote that refuses each push.
class ReadOnlyTree {
public:
  explicit ReadOnlyTree(const QString &root) {
    makeReadOnly(root);
    QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
      makeReadOnly(it.next());
    }
  }

  [[nodiscard]] bool isSet() const {
    return std::ranges::all_of(
        m_changes, [](const auto &change) { return change->isSet(); });
  }

private:
  void makeReadOnly(const QString &folder) {
    m_changes.push_back(std::make_unique<PermissionChange>(
        folder, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
  }

  std::vector<std::unique_ptr<PermissionChange>> m_changes;
};

// A format of .txt files that merges each file as the local side, so that
// each merge shows in the log.
class LocalSideFormat final : public DocumentFormat {
public:
  [[nodiscard]] QString id() const override { return u"local"_s; }
  [[nodiscard]] QStringList extensions() const override { return {u"txt"_s}; }
  [[nodiscard]] qint64 factsLimit() const override { return 1024; }
  [[nodiscard]] QByteArray factsVersion(const FactsContext &) const override {
    return "local";
  }
  [[nodiscard]] DocumentFacts readFacts(const FactsSource &source,
                                        const FactsContext &) const override {
    DocumentFacts facts;
    facts.title = source.fileName;
    return facts;
  }
  [[nodiscard]] std::optional<MergedFile>
  merged(const FileVersions &versions) const override {
    return MergedFile{.bytes = versions.ours, .keepsTheirs = false};
  }
};

// A sync service on the data folder of `remote`, with timers of the test.
class Service {
public:
  Service(const Remote &remote, SyncHost &host,
          std::function<void(QUuid, const GitProgress &)> progress = {},
          const FormatRegistry *formats = nullptr)
      : m_service(std::make_unique<SyncService>(
            SyncContext{.dataFolder = remote.data().path(),
                        .host = &host,
                        .secrets = &m_secrets,
                        .clock = thursdayMorning,
                        .timers = m_timers.factory(),
                        .progress = std::move(progress),
                        .formats = formats})) {
    m_service->setRepositories({remote.repository()});
  }

  [[nodiscard]] SyncService *operator->() const { return m_service.get(); }
  [[nodiscard]] SyncService *get() const { return m_service.get(); }
  [[nodiscard]] const FakeTimers &timers() const { return m_timers; }
  void quit() { m_service.reset(); }

private:
  MemoryStore m_secrets;
  FakeTimers m_timers;
  std::unique_ptr<SyncService> m_service;
};

// An editor of the open note of a workspace, in a TextEdit.
class Editing {
public:
  Editing(Workspace &workspace, const AppData &data)
      : m_configuration(data.configurationPath()) {
    m_configuration.setAutoSave(false);
    m_component.setData("import QtQuick\nTextEdit {}"_ba, QUrl());
    m_text.reset(qobject_cast<QQuickItem *>(m_component.create()));
    m_session.setWorkspace(&workspace);
    m_controller.setSession(&m_session);
    m_controller.setConfiguration(&m_configuration);
    m_controller.setEditor(m_text.get());
  }

  // Edit mode, after the session read the open note.
  void activate() {
    if (QTest::qWaitFor([this] {
          return m_session.load() == m_session.workspace()->documentLoad();
        })) {
      m_controller.setActive(true);
    }
  }
  void save() { m_controller.save(); }

  [[nodiscard]] QString shown() const {
    return m_text ? m_text->property("text").toString() : QString();
  }
  bool type(int position, const QString &text) {
    return QMetaObject::invokeMethod(
        m_text.get(), "insert", Q_ARG(int, position), Q_ARG(QString, text));
  }

private:
  AppConfiguration m_configuration;
  NoteSession m_session;
  QQmlEngine m_engine;
  QQmlComponent m_component{&m_engine};
  std::unique_ptr<QQuickItem> m_text;
  EditorController m_controller;
};

// Waits until the worker did each task that came before this call, and the
// main thread took their answers.
bool workerIsIdle(Workspace &workspace) {
  const auto done = std::make_shared<bool>(false);
  workspace.runOnWorker([done] {
    QMetaObject::invokeMethod(
        QCoreApplication::instance(), [done] { *done = true; },
        Qt::QueuedConnection);
  });
  return QTest::qWaitFor([&done] { return *done; });
}

// The titles of the notes at the root of the open repository.
QStringList titlesAtTheRoot(Workspace &workspace) {
  auto listed = workspace.listFolder({}, {});
  if (!QTest::qWaitFor([&listed] { return listed.isFinished(); })) {
    return {u"no list"_s};
  }
  const auto content = listed.result();
  if (!content) {
    return {content.error()};
  }
  QStringList titles;
  titles.reserve(content->notes.size());
  for (const IndexedDocument &note : content->notes) {
    titles.append(note.title);
  }
  titles.sort();
  return titles;
}

} // namespace

class tst_SyncService : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void requestDuringARunQueuesOneRun();
  void tenSavesStartOneSync();
  void downloadedNoteUpdatesTheIndex();
  void changedEditorIsSavedBeforeTheCommit();
  void saveStartsTheSync();
  void scheduleStartsASyncAtItsInterval();
  void blockedRepositoryWaitsForTheUser();
  void logHasOneLineForEachChangedPath();
  void failedPushKeepsTheReceivedNotes();
  void resetWritesEachPathInTheLog();
  void failedPushAfterAMergeLogsTheMerge();
  void logKeepsEachLineOfAFailure();
  void quitDuringASyncStopsItCleanly();
  void quitDuringACloneLeavesNoRepository();
  void timerStartedByItsActionFiresAgain();

private:
  GitLibrary m_gitLibrary;
  QTemporaryDir m_emptyConfiguration;
};

void tst_SyncService::initTestCase() {
  QVERIFY(m_emptyConfiguration.isValid());
  QVERIFY(isolateGitConfiguration(m_emptyConfiguration.path()));
}

void tst_SyncService::init() { QTest::failOnWarning(); }

void tst_SyncService::requestDuringARunQueuesOneRun() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make({u"a.md"_s});
  QVERIFY2(made, errorOf(made).constData());
  CountingHost host;
  const Service service(remote, host);
  const QUuid id = remote.repository().id;
  host.hold();
  service->request(id, SyncTrigger::Button);
  QCOMPARE(host.syncs(), 1);

  for (int save = 0; save < 3; ++save) {
    service->request(id, SyncTrigger::Button);
  }
  QCOMPARE(host.syncs(), 1);
  host.release();

  QTRY_COMPARE(host.syncs(), 2);
  QTRY_VERIFY(!isBusy(service->state(id)));
  QCOMPARE(host.syncs(), 2);
  QVERIFY2(service->state(id) == SyncState::Idle,
           qPrintable(service->error(id)));
}

void tst_SyncService::tenSavesStartOneSync() {
  Remote remote;
  QVERIFY(remote.isValid());
  SyncSettings sync;
  sync.triggers.save = true;
  const auto made = remote.make({u"a.md"_s}, sync);
  QVERIFY2(made, errorOf(made).constData());
  CountingHost host;
  const Service service(remote, host);
  const QUuid id = remote.repository().id;

  for (int save = 0; save < 10; ++save) {
    service->request(id, SyncTrigger::Save);
  }
  QCOMPARE(host.syncs(), 0);
  FakeTimer *const wait = service.timers().active(SyncService::saveDelay);
  QVERIFY(wait != nullptr);
  wait->fire();

  QTRY_VERIFY(!isBusy(service->state(id)));
  QCOMPARE(host.syncs(), 1);
}

void tst_SyncService::downloadedNoteUpdatesTheIndex() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make({u"note.md"_s});
  QVERIFY2(made, errorOf(made).constData());
  Workspace workspace(remote.data().path(), noteFormats(), thursdayMorning);
  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  QCOMPARE(titlesAtTheRoot(workspace), QStringList{u"note.md"_s});
  auto other = remote.device(u"other"_s);
  QVERIFY2(other, errorOf(other).constData());
  QVERIFY(writeFile(remote.deviceFile(u"other"_s, u"note.md"_s), "# New\n"));
  const auto pushed = other->sync(syncOptions(), {});
  QVERIFY2(pushed, errorOf(pushed).constData());
  const Service service(remote, workspace);
  const QUuid id = remote.repository().id;

  service->request(id, SyncTrigger::Button);

  QTRY_VERIFY(!isBusy(service->state(id)));
  QVERIFY2(service->state(id) == SyncState::Idle,
           qPrintable(service->error(id)));
  QCOMPARE(titlesAtTheRoot(workspace), QStringList{u"New"_s});
}

void tst_SyncService::changedEditorIsSavedBeforeTheCommit() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make({u"note.md"_s});
  QVERIFY2(made, errorOf(made).constData());
  Workspace workspace(remote.data().path(), noteFormats(), thursdayMorning);
  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  Editing editing(workspace, remote.data());
  workspace.setDocumentPath(u"note.md"_s);
  QTRY_COMPARE(workspace.documentPath(), u"note.md"_s);
  editing.activate();
  QTRY_COMPARE(editing.shown(), u"# note.md\n"_s);
  QVERIFY(editing.type(0, u"mine "_s));
  const Service service(remote, workspace);
  const QUuid id = remote.repository().id;

  service->request(id, SyncTrigger::Button);

  QTRY_VERIFY(!isBusy(service->state(id)));
  QVERIFY2(service->state(id) == SyncState::Idle,
           qPrintable(service->error(id)));
  auto other = remote.device(u"other"_s);
  QVERIFY2(other, errorOf(other).constData());
  QCOMPARE(contentOf(remote.deviceFile(u"other"_s, u"note.md"_s)),
           "mine # note.md\n"_ba);
}

void tst_SyncService::saveStartsTheSync() {
  Remote remote;
  QVERIFY(remote.isValid());
  SyncSettings sync;
  sync.triggers.save = true;
  const auto made = remote.make({u"note.md"_s}, sync);
  QVERIFY2(made, errorOf(made).constData());
  Workspace workspace(remote.data().path(), noteFormats(), thursdayMorning);
  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  const Service service(remote, workspace);
  MemoryStore secrets;
  const SyncController controller(&workspace, service.get(), &secrets);
  const QUuid id = remote.repository().id;
  auto stored = workspace.saveSync(id, remote.repository().sync);
  QTRY_VERIFY(stored.isFinished());
  QVERIFY2(stored.result(), errorOf(stored.result()).constData());
  Editing editing(workspace, remote.data());
  workspace.setDocumentPath(u"note.md"_s);
  QTRY_COMPARE(workspace.documentPath(), u"note.md"_s);
  editing.activate();
  QTRY_COMPARE(editing.shown(), u"# note.md\n"_s);
  QVERIFY(editing.type(0, u"mine "_s));

  editing.save();

  QTRY_VERIFY(service.timers().active(SyncService::saveDelay) != nullptr);
  service.timers().active(SyncService::saveDelay)->fire();
  QTRY_VERIFY(!isBusy(service->state(id)));
  QVERIFY2(service->state(id) == SyncState::Idle,
           qPrintable(service->error(id)));
  auto other = remote.device(u"other"_s);
  QVERIFY2(other, errorOf(other).constData());
  QCOMPARE(contentOf(remote.deviceFile(u"other"_s, u"note.md"_s)),
           "mine # note.md\n"_ba);
}

void tst_SyncService::scheduleStartsASyncAtItsInterval() {
  Remote remote;
  QVERIFY(remote.isValid());
  SyncSettings sync;
  sync.triggers.schedule = true;
  sync.intervalMinutes = 10;
  const auto made = remote.make({u"a.md"_s}, sync);
  QVERIFY2(made, errorOf(made).constData());
  CountingHost host;
  const Service service(remote, host);
  const QUuid id = remote.repository().id;
  FakeTimer *const schedule = service.timers().active(10min);
  QVERIFY(schedule != nullptr);

  schedule->fire();

  QCOMPARE(host.syncs(), 1);
  QTRY_VERIFY(!isBusy(service->state(id)));
  QVERIFY(schedule->isActive());
  QCOMPARE(schedule->interval(), 10min);
}

void tst_SyncService::blockedRepositoryWaitsForTheUser() {
  Remote remote;
  QVERIFY(remote.isValid());
  SyncSettings sync;
  sync.triggers.schedule = true;
  sync.triggers.save = true;
  const QStringList notes = numberedNotes(20);
  const auto made = remote.make(notes, sync);
  QVERIFY2(made, errorOf(made).constData());
  const QStringList removed = notes.first(12);
  for (const QString &note : removed) {
    QVERIFY(QFile::remove(remote.data().filePath(remote.repository(), note)));
  }
  CountingHost host;
  const Service service(remote, host);
  const QUuid id = remote.repository().id;
  service->request(id, SyncTrigger::Button);
  QTRY_COMPARE(service->state(id), SyncState::Blocked);
  QCOMPARE(service->guard(id).missing, 12);

  FakeTimer *const schedule =
      service.timers().active(std::chrono::minutes(defaultSyncInterval));
  QVERIFY(schedule != nullptr);
  schedule->fire();
  service->request(id, SyncTrigger::Save);
  if (FakeTimer *const wait = service.timers().active(SyncService::saveDelay)) {
    wait->fire();
  }

  QCOMPARE(host.syncs(), 1);
  QCOMPARE(service->state(id), SyncState::Blocked);
  service->request(id, SyncTrigger::Button);
  QCOMPARE(host.syncs(), 2);
  QTRY_COMPARE(service->state(id), SyncState::Blocked);
  QCOMPARE(remote.remoteFiles(), notes);
}

void tst_SyncService::logHasOneLineForEachChangedPath() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make({u"a.md"_s});
  QVERIFY2(made, errorOf(made).constData());
  auto other = remote.device(u"other"_s);
  QVERIFY2(other, errorOf(other).constData());
  const QStringList received{u"b.md"_s, u"c.md"_s, u"folder/d.md"_s};
  QVERIFY(QDir().mkpath(remote.deviceFile(u"other"_s, u"folder"_s)));
  for (const QString &path : received) {
    QVERIFY(writeFile(remote.deviceFile(u"other"_s, path), "x"));
  }
  const auto pushed = other->sync(syncOptions(), {});
  QVERIFY2(pushed, errorOf(pushed).constData());
  QVERIFY(remote.data().put(remote.repository(), u"e.md"_s, "e"));
  CountingHost host;
  const Service service(remote, host);
  const QUuid id = remote.repository().id;

  service->request(id, SyncTrigger::Button);

  QTRY_VERIFY(!isBusy(service->state(id)));
  QVERIFY2(service->state(id) == SyncState::Idle,
           qPrintable(service->error(id)));
  const QStringList lines = service->logLines(id);
  const QStringList paths = received + QStringList{u"e.md"_s};
  for (const QString &path : paths) {
    const auto withPath = std::ranges::count_if(
        lines, [&path](const QString &line) { return line.endsWith(path); });
    QCOMPARE(withPath, 1);
  }
  QCOMPARE(host.changed(), received);
}

void tst_SyncService::failedPushKeepsTheReceivedNotes() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make({u"note.md"_s});
  QVERIFY2(made, errorOf(made).constData());
  auto other = remote.device(u"other"_s);
  QVERIFY2(other, errorOf(other).constData());
  QVERIFY(writeFile(remote.deviceFile(u"other"_s, u"note.md"_s), "# New\n"));
  const auto pushed = other->sync(syncOptions(), {});
  QVERIFY2(pushed, errorOf(pushed).constData());
  QVERIFY(remote.data().put(remote.repository(), u"b.md"_s, "# B\n"));
  const ReadOnlyTree refusing(remote.url());
  QVERIFY(refusing.isSet());
  CountingHost host;
  const Service service(remote, host);
  const QUuid id = remote.repository().id;

  service->request(id, SyncTrigger::Button);

  QTRY_VERIFY(!isBusy(service->state(id)));
  QCOMPARE(service->state(id), SyncState::Failed);
  QCOMPARE(host.changed(), QStringList{u"note.md"_s});
  const QString log = service->logLines(id).join(u'\n');
  QVERIFY(log.contains(u"receive modified\tnote.md"_s));
  QVERIFY(log.contains(u"commit added\tb.md"_s));
}

// A blank line of the text of a server left the log, and a line of that text
// with only a date started an entry of its own.
void tst_SyncService::logKeepsEachLineOfAFailure() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make({u"a.md"_s});
  QVERIFY2(made, errorOf(made).constData());
  CountingHost host;
  const Service service(remote, host);
  const QUuid id = remote.repository().id;
  const QString log = QDir(remote.data().path()).filePath(AppPaths::log(id));
  QVERIFY(QDir().mkpath(QFileInfo(log).absolutePath()));
  QVERIFY(writeFile(log, "2026-03-05T09:15:00\tfailed\tThe server said:\n"
                         "first\n\n2026-03-05\nlast\n"
                         "2026-03-05T09:20:00\tsynced\t\n"));

  const QStringList entries = service->logLines(id);

  QCOMPARE(entries,
           (QStringList{u"2026-03-05T09:20:00\tsynced\t"_s,
                        u"2026-03-05T09:15:00\tfailed\tThe server said:\n"
                        u"first\n\n2026-03-05\nlast"_s}));
}

// A push that failed after the merge of a format left the merge out of the
// log.
void tst_SyncService::failedPushAfterAMergeLogsTheMerge() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make({u"data.txt"_s});
  QVERIFY2(made, errorOf(made).constData());
  auto other = remote.device(u"other"_s);
  QVERIFY2(other, errorOf(other).constData());
  QVERIFY(writeFile(remote.deviceFile(u"other"_s, u"data.txt"_s), "other\n"));
  const auto pushed = other->sync(syncOptions(), {});
  QVERIFY2(pushed, errorOf(pushed).constData());
  QVERIFY(remote.data().put(remote.repository(), u"data.txt"_s, "local\n"));
  const ReadOnlyTree refusing(remote.url());
  QVERIFY(refusing.isSet());
  FormatRegistry formats;
  QVERIFY(formats.add(std::make_unique<LocalSideFormat>()));
  CountingHost host;
  const Service service(remote, host, {}, &formats);
  const QUuid id = remote.repository().id;

  service->request(id, SyncTrigger::Button);

  QTRY_VERIFY(!isBusy(service->state(id)));
  QCOMPARE(service->state(id), SyncState::Failed);
  const QString log = service->logLines(id).join(u'\n');
  QVERIFY2(log.contains(u"\tmerge\tdata.txt"_s), qPrintable(log));
}

// A reset to the remote branch wrote nothing in the log.
void tst_SyncService::resetWritesEachPathInTheLog() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make({u"a.md"_s, u"b.md"_s});
  QVERIFY2(made, errorOf(made).constData());
  QVERIFY(remote.data().put(remote.repository(), u"a.md"_s, "# Local\n"));
  CountingHost host;
  const Service service(remote, host);
  const QUuid id = remote.repository().id;
  const auto plan = service->resetPlan(id);
  QTRY_VERIFY(plan.isFinished());
  QVERIFY2(plan.result(), errorOf(plan.result()).constData());
  QCOMPARE(plan.result()->paths, QStringList{u"a.md"_s});

  const auto reset = service->reset(id, *plan.result());

  QTRY_VERIFY(reset.isFinished());
  QVERIFY2(reset.result(), errorOf(reset.result()).constData());
  const QStringList lines = service->logLines(id);
  QVERIFY2(std::ranges::any_of(lines,
                               [](const QString &line) {
                                 return line.endsWith(u"\treset\ta.md"_s);
                               }),
           qPrintable(lines.join(u'\n')));
}

void tst_SyncService::quitDuringASyncStopsItCleanly() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make({u"a.md"_s});
  QVERIFY2(made, errorOf(made).constData());
  QVERIFY(remote.data().put(remote.repository(), u"b.md"_s, "b"));
  const QString before = remote.head();
  QSemaphore pushing;
  std::atomic_bool quitting = false;
  CountingHost host;
  Service service(remote, host,
                  [&pushing, &quitting](QUuid, const GitProgress &progress) {
                    if (progress.stage != GitStage::Push) {
                      return;
                    }
                    pushing.release();
                    while (!quitting.load()) {
                      QThread::msleep(1);
                    }
                    // The quit cancels the sync while the push waits here.
                    QThread::msleep(100);
                  });
  const QUuid id = remote.repository().id;
  service->request(id, SyncTrigger::Button);
  QVERIFY(QTest::qWaitFor([&pushing] { return pushing.tryAcquire(); }));

  quitting = true;
  service.quit();

  QCOMPARE(remote.head(), before);
  QCOMPARE(locksIn(remote.folder() + u"/.git"_s), QStringList());
  auto git = GitRepository::open(remote.folder());
  QVERIFY2(git, errorOf(git).constData());
  const auto synced = git->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  QCOMPARE(remote.remoteFiles(), (QStringList{u"a.md"_s, u"b.md"_s}));
}

void tst_SyncService::quitDuringACloneLeavesNoRepository() {
  Remote remote;
  QVERIFY(remote.isValid());
  const auto made = remote.make(numberedNotes(20));
  QVERIFY2(made, errorOf(made).constData());
  Workspace workspace(remote.data().path(), noteFormats(), thursdayMorning);
  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  MemoryStore secrets;
  QSemaphore cloning;
  std::atomic_bool quitting = false;
  auto service = std::make_unique<SyncService>(SyncContext{
      .dataFolder = remote.data().path(),
      .host = &workspace,
      .secrets = &secrets,
      .clock = thursdayMorning,
      .timers = makeQtTimer,
      .progress = [&cloning, &quitting](QUuid, const GitProgress &) {
        cloning.release();
        while (!quitting.load()) {
          QThread::msleep(1);
        }
        // The quit cancels the clone while it waits here.
        QThread::msleep(100);
      }});
  auto controller =
      std::make_unique<SyncController>(&workspace, service.get(), &secrets);
  controller->clone(u"Cloned"_s, {{u"url"_s, remote.url()}});
  QVERIFY(QTest::qWaitFor([&cloning] { return cloning.tryAcquire(); }));

  quitting = true;
  controller = nullptr;
  service.reset();

  QVERIFY(workerIsIdle(workspace));
  QCOMPARE(workspace.repositories().size(), 1);
  QCOMPARE(QDir(remote.data().path() + u"/repositories"_s)
               .entryList(QDir::Dirs | QDir::NoDotAndDotDot),
           QStringList{remote.repository().id.toString(QUuid::WithoutBraces)});
}

void tst_SyncService::timerStartedByItsActionFiresAgain() {
  const std::unique_ptr<Timer> timer = makeQtTimer();
  qsizetype fired = 0;
  const QString label = u"schedule"_s;
  // As the schedule does, the action starts its timer again, and then reads
  // what it holds.
  timer->start(1ms, [&timer, &fired, label] {
    timer->start(1ms, [&fired] { ++fired; });
    fired += label.size();
  });

  QTRY_COMPARE(fired, label.size() + 1);
}

QTEST_MAIN(tst_SyncService)
#include "tst_syncservice.moc"
