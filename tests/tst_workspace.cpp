#include "appconfiguration.h"
#include "appdata.h"
#include "apppaths.h"
#include "binmodel.h"
#include "clock.h"
#include "destinationmodel.h"
#include "documentlinkmodels.h"
#include "noteformats.h"
#include "notelistmodel.h"
#include "notesession.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModelTester>
#include <QAtomicInteger>
#include <QCoreApplication>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QMetaObject>
#include <QMetaProperty>
#include <QObject>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QStringList>
#include <QTest>
#include <QThread>
#include <QUuid>

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// A clock that a test moves while the worker thread reads it.
class TestClock {
public:
  [[nodiscard]] Clock clock() const {
    return [msecs = m_msecs] {
      return QDateTime::fromMSecsSinceEpoch(msecs->loadRelaxed());
    };
  }
  void passDays(int days) const {
    m_msecs->storeRelaxed(QDateTime::fromMSecsSinceEpoch(m_msecs->loadRelaxed())
                              .addDays(days)
                              .toMSecsSinceEpoch());
  }

private:
  std::shared_ptr<QAtomicInteger<qint64>> m_msecs =
      std::make_shared<QAtomicInteger<qint64>>(
          thursdayMorning().toMSecsSinceEpoch());
};

// The PDF files of the tests of the second pass: the text of a file is its
// content. While the format is held, each read waits for the end of the hold,
// or for its cancel if it sees it, until `length` after the hold.
class LaterFormat final : public DocumentFormat {
public:
  [[nodiscard]] QString id() const override { return u"pdf"_s; }
  [[nodiscard]] QStringList extensions() const override { return {u"pdf"_s}; }
  [[nodiscard]] qint64 factsLimit() const override {
    return qint64{1024} * 1024;
  }
  [[nodiscard]] QByteArray factsVersion(const FactsContext &) const override {
    return "1"_ba;
  }
  [[nodiscard]] bool readsFactsLater() const override { return true; }
  [[nodiscard]] DocumentFacts readFacts(const FactsSource &source,
                                        const FactsContext &) const override {
    m_started.fetch_add(1);
    m_running.fetch_add(1);
    while (m_held.load() &&
           !(m_seesCancel.load() && source.cancelled->load()) &&
           QDateTime::currentMSecsSinceEpoch() < m_heldUntil.load()) {
      std::this_thread::sleep_for(1ms);
    }
    if (source.cancelled->load()) {
      m_cancelled.fetch_add(1);
    }
    DocumentFacts facts;
    facts.title = source.fileName;
    facts.text = QString::fromUtf8(source.file->readAll());
    m_running.fetch_sub(1);
    return facts;
  }

  void hold(std::chrono::milliseconds length = 10s,
            bool seesCancel = true) const {
    m_heldUntil.store(QDateTime::currentMSecsSinceEpoch() + length.count());
    m_seesCancel.store(seesCancel);
    m_held.store(true);
  }
  void release() const { m_held.store(false); }
  // Ends the hold, and counts from 0 again.
  void reset() const {
    release();
    m_started.store(0);
    m_cancelled.store(0);
  }
  // The reads that started.
  [[nodiscard]] int started() const { return m_started.load(); }
  // The reads that saw their cancel.
  [[nodiscard]] int cancelled() const { return m_cancelled.load(); }
  // The reads that did not end.
  [[nodiscard]] int running() const { return m_running.load(); }

private:
  mutable std::atomic_bool m_held{false};
  mutable std::atomic_bool m_seesCancel{true};
  mutable std::atomic_int m_running{0};
  mutable std::atomic<qint64> m_heldUntil{0};
  mutable std::atomic_int m_started{0};
  mutable std::atomic_int m_cancelled{0};
};

// Markdown, and LaterFormat for the PDF files.
const FormatRegistry &laterFormats() {
  static const FormatRegistry formats = [] {
    FormatRegistry made;
    // Two formats with their own IDs and extensions: nothing can refuse them.
    std::ignore = made.add(std::make_unique<MarkdownFormat>());
    std::ignore = made.add(std::make_unique<LaterFormat>());
    return made;
  }();
  return formats;
}

const LaterFormat &laterFormat() {
  return *dynamic_cast<const LaterFormat *>(laterFormats().format(u"pdf"_s));
}

// A workspace on a data folder, and the notes list of its current folder.
class Session {
public:
  explicit Session(const AppData &data, Clock clock = thursdayMorning,
                   const FormatRegistry &formats = noteFormats())
      : m_workspace(data.path(), formats, std::move(clock)),
        m_configuration(data.configurationPath()) {
    m_notes.setConfiguration(&m_configuration);
    m_notes.setWorkspace(&m_workspace);
  }

  Workspace &workspace() { return m_workspace; }
  AppConfiguration &configuration() { return m_configuration; }
  NoteListModel &notes() { return m_notes; }

private:
  Workspace m_workspace;
  AppConfiguration m_configuration;
  NoteListModel m_notes;
  QAbstractItemModelTester m_tester{&m_notes};
};

QStringList pathsOf(const NoteListModel &model) {
  return columnOf(model, NoteListModel::PathRole);
}

QStringList titlesOf(const NoteListModel &model) {
  return columnOf(model, NoteListModel::TitleRole);
}

} // namespace

class tst_Workspace : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void typedTitleShowsAfterANameReplacement();
  void deleteMovesTheSelectionToTheBin();
  void pinChangesOneLineOfTheFile();
  void moveToAnotherRepositoryUpdatesBothLists();
  void renameOfAFolderKeepsTheOpenNote();
  void fleetingNoteGetsANameFromTheClock();
  void restoreFromTheBinShowsInTheList();
  void newNoteOpensInThePane();
  void destinationPickerLeavesOutTheSourceFolder();
  void deleteRunsTheExpiryOfTheBin();
  void saveDuringAScanUpdatesTheIndex();
  void expiryChangeKeepsTheBinItems();
  void pinOfTheSelectionChangesOnlyNotes();
  void pinOfANoteThatIsNotValidTextNamesIt();
  void quitDuringWorkClosesTheConnectionsOnTheWorker();
  void pickerRefusesATargetInsideTheSources();
  void pickerSendsToTheRepositoryThatItShows();
  void pickerClearsItsRowsWhenItsSourcesOrTargetChange();
  void failedOpenLetsTheUserChooseAgain();
  void failedStartStillListsTheRepositories();
  void startSkipsARepositoryWhoseStateCannotOpen();
  void failedSaveShowsWhatTheListHolds();
  void closeDuringAReadKeepsTheNoteClosed();
  void renameUpdatesTheIndexWhenTheLocalStateFails();
  void startWithTheLastNoteGoneShowsNoError();
  void refreshClosesANoteThatWentAway();
  void expiryStepsKeepTheSidebar();
  void folderLinkIsNoDestination();
  void recentListIsFullWithMissingFiles();
  void saveListsNoFolders();
  void saveKeepsTheLinkLists();
  void fragmentOfTheOpenDocumentNotifies();
  void linkToTheOpenDocumentWinsOverAnOpenThatRuns();
  void listShowsBeforeTheTextOfThePdfs();
  void saveDoesNotWaitForAPdf();
  void syncDoesNotStopThePass();
  void pendingFilesGoOnAfterARestart();
  void endWaitsForTheReadOfTheRepositoryBefore();
};

namespace {

// Waits until the worker did each task that came before this call, and the
// main thread took their answers.
bool workerIsIdle(Workspace &workspace) {
  QSignalSpy refreshed(&workspace, &Workspace::documentsChanged);
  workspace.refresh();
  return refreshed.wait();
}

} // namespace

void tst_Workspace::typedTitleShowsAfterANameReplacement() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  Session session(data);
  QTRY_VERIFY(!session.workspace().repositoryId().isEmpty());

  session.notes().createNote(u"Why? Because"_s);

  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"Why_ Because.md"_s});
  QTRY_COMPARE(titlesOf(session.notes()), QStringList{u"Why? Because"_s});
}

void tst_Workspace::deleteMovesTheSelectionToTheBin() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n"));
  Session session(data);
  BinModel bin;
  bin.setWorkspace(&session.workspace());
  QTRY_COMPARE(session.notes().rowCount(), 2);
  session.notes().toggleSelected(
      static_cast<int>(pathsOf(session.notes()).indexOf(u"a.md"_s)));
  QCOMPARE(session.notes().selectedPaths(), QStringList{u"a.md"_s});

  session.notes().moveToBin(session.notes().selectedPaths());

  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"b.md"_s});
  QTRY_COMPARE(columnOf(bin, BinModel::PathRole), QStringList{u"a.md"_s});
  const QString item = bin.data(bin.index(0), BinModel::IdRole).toString();
  QCOMPARE(contentOf(QDir(data.path())
                         .filePath(AppPaths::trash(repository->id) + u'/' +
                                   item + u"/a.md"_s)),
           "# A\n"_ba);
  QVERIFY(!QFile::exists(data.filePath(*repository, u"a.md"_s)));
}

void tst_Workspace::pinChangesOneLineOfTheFile() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"plan.md"_s,
                   "---\ntitle:   Plan\ntags: [a, b]\n---\n# Plan\n\nText\n"));
  Session session(data);
  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"plan.md"_s});

  session.notes().setPinned({u"plan.md"_s}, true);

  QTRY_VERIFY(session.notes()
                  .data(session.notes().index(0), NoteListModel::PinnedRole)
                  .toBool());
  QCOMPARE(
      contentOf(data.filePath(*repository, u"plan.md"_s)),
      "---\ntitle:   Plan\ntags: [a, b]\npin: true\n---\n# Plan\n\nText\n"_ba);
}

void tst_Workspace::moveToAnotherRepositoryUpdatesBothLists() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto source = data.addRepository(u"Notes"_s);
  QVERIFY2(source, errorOf(source).constData());
  const auto target = data.addRepository(u"Archive"_s);
  QVERIFY2(target, errorOf(target).constData());
  QVERIFY(data.put(*source, u"a.md"_s, "# A\n", thursdayMorning()));
  QVERIFY(data.put(*source, u"b.md"_s, "# B\n", thursdayMorning()));
  QVERIFY(data.put(*target, u"Old/c.md"_s, "# C\n", thursdayMorning()));
  Session session(data);
  DestinationModel destinations;
  destinations.setWorkspace(&session.workspace());
  QTRY_COMPARE(pathsOf(session.notes()), (QStringList{u"a.md"_s, u"b.md"_s}));
  destinations.setPaths({u"a.md"_s});
  destinations.setRepositoryId(target->id.toString(QUuid::WithoutBraces));
  QTRY_COMPARE(columnOf(destinations, DestinationModel::PathRole),
               (QStringList{QString(), u"Old"_s}));

  destinations.moveTo(u"Old"_s);

  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"b.md"_s});
  const QString targetId = target->id.toString(QUuid::WithoutBraces);
  session.workspace().setRepositoryId(targetId);
  QTRY_COMPARE(session.workspace().repositoryId(), targetId);
  session.workspace().setFolder(u"Old"_s);
  QTRY_COMPARE(pathsOf(session.notes()),
               (QStringList{u"Old/a.md"_s, u"Old/c.md"_s}));
}

void tst_Workspace::renameOfAFolderKeepsTheOpenNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Projects/plan.md"_s, "# Plan\n\nSteps\n"));
  Session session(data);
  NoteSession note;
  note.setWorkspace(&session.workspace());
  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"Projects"_s});
  session.workspace().setDocumentPath(u"Projects/plan.md"_s);
  QTRY_COMPARE(session.workspace().documentPath(), u"Projects/plan.md"_s);

  session.notes().rename(u"Projects"_s, u"Work"_s);

  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"Work"_s});
  QCOMPARE(session.workspace().documentPath(), u"Work/plan.md"_s);
  QTRY_COMPARE(note.text(), u"# Plan\n\nSteps\n"_s);
}

void tst_Workspace::fleetingNoteGetsANameFromTheClock() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  Session session(data);
  QTRY_VERIFY(!session.workspace().repositoryId().isEmpty());

  session.notes().createFleetingNote();
  session.notes().createFleetingNote();

  QTRY_COMPARE(session.notes().rowCount(), 2);
  QVERIFY(QFile::exists(data.filePath(*repository, u"20260305091500.md"_s)));
  QVERIFY(QFile::exists(data.filePath(*repository, u"20260305091500 2.md"_s)));
}

void tst_Workspace::restoreFromTheBinShowsInTheList() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n", thursdayMorning()));
  Session session(data);
  BinModel bin;
  bin.setWorkspace(&session.workspace());
  QTRY_COMPARE(session.notes().rowCount(), 2);
  session.notes().moveToBin({u"a.md"_s});
  QTRY_COMPARE(bin.rowCount(), 1);
  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"b.md"_s});

  bin.restore(bin.data(bin.index(0), BinModel::IdRole).toString());

  QTRY_COMPARE(pathsOf(session.notes()), (QStringList{u"a.md"_s, u"b.md"_s}));
  QTRY_COMPARE(bin.rowCount(), 0);
}

void tst_Workspace::newNoteOpensInThePane() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"old.md"_s, "# Old\n"));
  Session session(data);
  QTRY_COMPARE(session.notes().rowCount(), 1);
  session.workspace().setDocumentPath(u"old.md"_s);
  QTRY_COMPARE(session.workspace().documentPath(), u"old.md"_s);

  session.notes().createNote(u"Fresh"_s);

  QTRY_COMPARE(session.workspace().documentPath(), u"Fresh.md"_s);
  QCOMPARE(session.workspace().documentTitle(), u"Fresh"_s);
}

void tst_Workspace::destinationPickerLeavesOutTheSourceFolder() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Moved/Inner/a.md"_s, "# A\n"));
  QVERIFY(data.put(*repository, u"Moved2/b.md"_s, "# B\n"));
  QVERIFY(data.put(*repository, u"Other/c.md"_s, "# C\n"));
  Session session(data);
  DestinationModel destinations;
  const QAbstractItemModelTester tester(&destinations);
  destinations.setWorkspace(&session.workspace());
  QTRY_VERIFY(!session.workspace().repositoryId().isEmpty());

  destinations.setPaths({u"Moved"_s});
  destinations.setRepositoryId(session.workspace().repositoryId());

  QTRY_COMPARE(columnOf(destinations, DestinationModel::PathRole),
               (QStringList{QString(), u"Moved2"_s, u"Other"_s}));
}

void tst_Workspace::deleteRunsTheExpiryOfTheBin() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"old.md"_s, "# Old\n"));
  QVERIFY(data.put(*repository, u"new.md"_s, "# New\n"));
  const TestClock time;
  Session session(data, time.clock());
  BinModel bin;
  bin.setWorkspace(&session.workspace());
  QTRY_COMPARE(session.notes().rowCount(), 2);
  session.notes().moveToBin({u"old.md"_s});
  QTRY_COMPARE(columnOf(bin, BinModel::PathRole), QStringList{u"old.md"_s});

  time.passDays(defaultBinExpiryDays + 1);
  session.notes().moveToBin({u"new.md"_s});

  QTRY_COMPARE(columnOf(bin, BinModel::PathRole), QStringList{u"new.md"_s});
}

void tst_Workspace::saveDuringAScanUpdatesTheIndex() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  for (int number = 0; number < 200; ++number) {
    QVERIFY(data.put(*repository, u"note %1.md"_s.arg(number),
                     "# Note\n\nSome words of a note.\n"));
  }
  Session session(data);
  QSignalSpy workspaceFailures(&session.workspace(), &Workspace::failed);
  QSignalSpy listFailures(&session.notes(), &NoteListModel::failed);
  QTRY_COMPARE(session.notes().rowCount(), 200);
  for (int number = 0; number < 200; ++number) {
    QVERIFY(data.put(*repository, u"note %1.md"_s.arg(number),
                     "# Note\n\nOther words of a note.\n"));
  }

  session.workspace().refresh();
  session.notes().setPinned({u"note 7.md"_s}, true);

  QTRY_COMPARE(session.notes()
                   .data(session.notes().index(0), NoteListModel::PathRole)
                   .toString(),
               u"note 7.md"_s);
  QCOMPARE(workspaceFailures.count(), 0);
  QCOMPARE(listFailures.count(), 0);
}

void tst_Workspace::expiryChangeKeepsTheBinItems() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"old.md"_s, "# Old\n"));
  const TestClock time;
  Session session(data, time.clock());
  BinModel bin;
  bin.setWorkspace(&session.workspace());
  QTRY_COMPARE(session.notes().rowCount(), 1);
  session.notes().moveToBin({u"old.md"_s});
  QTRY_COMPARE(columnOf(bin, BinModel::PathRole), QStringList{u"old.md"_s});
  time.passDays(2);

  // The steps of the spin box down to 0, which keeps the items forever.
  for (int days = defaultBinExpiryDays - 1; days >= 0; --days) {
    session.workspace().setBinExpiryDays(days);
  }

  QTRY_COMPARE(session.workspace().binExpiryDays(), 0);
  QVERIFY(workerIsIdle(session.workspace()));
  QCOMPARE(columnOf(bin, BinModel::PathRole), QStringList{u"old.md"_s});
}

void tst_Workspace::pinOfTheSelectionChangesOnlyNotes() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  QVERIFY(data.put(*repository, u"paper.pdf"_s, "%PDF-1.7\n"));
  QVERIFY(data.put(*repository, u"Folder/inner.md"_s, "# Inner\n"));
  Session session(data);
  QSignalSpy failures(&session.workspace(), &Workspace::failed);
  session.configuration().setShowsOtherFiles(true);
  QTRY_COMPARE(pathsOf(session.notes()),
               (QStringList{u"Folder"_s, u"a.md"_s, u"paper.pdf"_s}));
  for (int row = 0; row < 3; ++row) {
    session.notes().toggleSelected(row);
  }

  session.notes().setPinned(session.notes().selectedPaths(), true);
  session.workspace().setMark({u"paper.pdf"_s}, Mark::Pinned, true);

  QTRY_VERIFY(session.notes()
                  .data(session.notes().index(1), NoteListModel::PinnedRole)
                  .toBool());
  QVERIFY(workerIsIdle(session.workspace()));
  QCOMPARE(contentOf(data.filePath(*repository, u"paper.pdf"_s)),
           "%PDF-1.7\n"_ba);
  QCOMPARE(failures.count(), 1);
}

void tst_Workspace::pinOfANoteThatIsNotValidTextNamesIt() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Latin.md"_s, "caf\xe9\n"));
  Session session(data);
  QSignalSpy failures(&session.workspace(), &Workspace::failed);
  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"Latin.md"_s});

  session.workspace().setMark({u"Latin.md"_s}, Mark::Pinned, true);

  QTRY_COMPARE(failures.count(), 1);
  QVERIFY2(failures.constFirst().constFirst().toString().contains(u"Latin.md"),
           qPrintable(failures.constFirst().constFirst().toString()));
  QCOMPARE(contentOf(data.filePath(*repository, u"Latin.md"_s)),
           "caf\xe9\n"_ba);
}

void tst_Workspace::quitDuringWorkClosesTheConnectionsOnTheWorker() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  auto workspace =
      std::make_unique<Workspace>(data.path(), noteFormats(), thursdayMorning);
  QTRY_VERIFY(!workspace->repositoryId().isEmpty());
  QSemaphore started;
  std::atomic<bool> closedDuringTask = false;
  // A task that keeps the worker busy, and sees a close of the connections of
  // the repository while it runs.
  workspace->runOnWorker([&started, &closedDuringTask] {
    const qsizetype connections = QSqlDatabase::connectionNames().size();
    started.release();
    const QDeadlineTimer deadline(300);
    while (!deadline.hasExpired()) {
      if (QSqlDatabase::connectionNames().size() < connections) {
        closedDuringTask = true;
        return;
      }
      QThread::msleep(5);
    }
  });
  started.acquire();

  workspace.reset();

  QVERIFY(!closedDuringTask);
}

void tst_Workspace::pickerRefusesATargetInsideTheSources() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Moved/Inner/a.md"_s, "# A\n"));
  QVERIFY(data.put(*repository, u"Other/b.md"_s, "# B\n"));
  Session session(data);
  DestinationModel destinations;
  destinations.setWorkspace(&session.workspace());
  QSignalSpy pickerFailures(&destinations, &DestinationModel::failed);
  QSignalSpy transferFailures(&session.workspace(), &Workspace::failed);
  QTRY_VERIFY(!session.workspace().repositoryId().isEmpty());
  destinations.setPaths({u"Other"_s});
  destinations.setRepositoryId(session.workspace().repositoryId());
  QTRY_COMPARE(columnOf(destinations, DestinationModel::PathRole),
               (QStringList{QString(), u"Moved"_s, u"Moved/Inner"_s}));

  destinations.setPaths({u"Moved"_s});
  destinations.copyTo(u"Moved/Inner"_s);

  QVERIFY(workerIsIdle(session.workspace()));
  QCOMPARE(pickerFailures.count(), 1);
  QCOMPARE(transferFailures.count(), 0);
}

void tst_Workspace::pickerSendsToTheRepositoryThatItShows() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"a.md"_s, "# A\n"));
  Session session(data);
  DestinationModel destinations;
  destinations.setWorkspace(&session.workspace());
  QTRY_COMPARE(session.notes().rowCount(), 1);
  destinations.setPaths({u"a.md"_s});
  destinations.setRepositoryId(notes->id.toString(QUuid::WithoutBraces));
  QTRY_COMPARE(destinations.rowCount(), 1);

  destinations.setRepositoryId(archive->id.toString(QUuid::WithoutBraces));
  destinations.copyTo(QString());

  QVERIFY(workerIsIdle(session.workspace()));
  QVERIFY(QFile::exists(data.filePath(*archive, u"a.md"_s)));
  QVERIFY(!QFile::exists(data.filePath(*notes, u"a 2.md"_s)));
}

void tst_Workspace::pickerClearsItsRowsWhenItsSourcesOrTargetChange() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"Folder/a.md"_s, "# A\n"));
  Session session(data);
  DestinationModel destinations;
  destinations.setWorkspace(&session.workspace());
  QTRY_VERIFY(!session.workspace().repositoryId().isEmpty());
  destinations.setPaths({u"Folder/a.md"_s});
  destinations.setRepositoryId(notes->id.toString(QUuid::WithoutBraces));
  QTRY_COMPARE(destinations.rowCount(), 2);

  destinations.setPaths({u"Folder"_s});
  const int afterThePaths = destinations.rowCount();
  QTRY_COMPARE(destinations.rowCount(), 1);
  destinations.setRepositoryId(archive->id.toString(QUuid::WithoutBraces));
  const int afterTheTarget = destinations.rowCount();

  QCOMPARE(afterThePaths, 0);
  QCOMPARE(afterTheTarget, 0);
}

void tst_Workspace::failedOpenLetsTheUserChooseAgain() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"a.md"_s, "# A\n"));
  Session session(data);
  QSignalSpy failures(&session.workspace(), &Workspace::failed);
  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"a.md"_s});
  QVERIFY(QDir(data.filePath(*archive, QString())).removeRecursively());

  session.workspace().setRepositoryId(
      archive->id.toString(QUuid::WithoutBraces));
  QTRY_COMPARE(failures.count(), 1);
  session.workspace().setRepositoryId(notes->id.toString(QUuid::WithoutBraces));

  QTRY_COMPARE(session.workspace().repositoryId(),
               notes->id.toString(QUuid::WithoutBraces));
  QVERIFY(workerIsIdle(session.workspace()));
  QCOMPARE(pathsOf(session.notes()), QStringList{u"a.md"_s});
  QCOMPARE(failures.count(), 1);
}

void tst_Workspace::failedStartStillListsTheRepositories() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  QVERIFY(data.addRepository(u"Archive"_s));
  QVERIFY(QDir(data.filePath(*notes, QString())).removeRecursively());
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  QSignalSpy failures(&workspace, &Workspace::failed);

  QTRY_COMPARE(failures.count(), 1);
  QCOMPARE(workspace.repositories().size(), 2);
}

void tst_Workspace::startSkipsARepositoryWhoseStateCannotOpen() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  // A folder where the file of the local state should be.
  QVERIFY(QDir(data.path()).mkpath(AppPaths::state(archive->id)));

  Workspace workspace(data.path(), noteFormats(), thursdayMorning);

  QTRY_COMPARE(workspace.repositoryId(),
               notes->id.toString(QUuid::WithoutBraces));
}

void tst_Workspace::failedSaveShowsWhatTheListHolds() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  RepositorySettings settings{.id = notes->id,
                              .title = u"Diary"_s,
                              .properties = notes->properties,
                              .uidRegex = {},
                              .excludedPaths = {},
                              .excludedTags = {}};
  // The title changes first, and the extension of no note stops the save.
  settings.properties.extension = u"exe"_s;

  const auto saved = workspace.saveRepository(settings);

  QTRY_VERIFY(saved.isFinished());
  QVERIFY(!saved.result());
  QCOMPARE(workspace.repositories().constFirst().title, u"Diary"_s);
}

void tst_Workspace::closeDuringAReadKeepsTheNoteClosed() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  Session session(data);
  QTRY_COMPARE(session.notes().rowCount(), 1);

  session.workspace().setDocumentPath(u"a.md"_s);
  session.workspace().setDocumentPath(QString());

  QVERIFY(workerIsIdle(session.workspace()));
  QCOMPARE(session.workspace().documentPath(), QString());
}

void tst_Workspace::renameUpdatesTheIndexWhenTheLocalStateFails() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  Session session(data);
  QSignalSpy failures(&session.workspace(), &Workspace::failed);
  QTRY_COMPARE(session.notes().rowCount(), 1);
  // An open gives the note a row in the local state.
  session.workspace().setDocumentPath(u"note.md"_s);
  QTRY_COMPARE(session.workspace().documentPath(), u"note.md"_s);
  // SQLite cannot write its journal in a folder that is read-only.
  const PermissionChange readOnly(QDir(data.path()).filePath(u"state"_s),
                                  QFileDevice::ReadOwner |
                                      QFileDevice::ExeOwner);
  QVERIFY(readOnly.isSet());

  session.notes().rename(u"note.md"_s, u"other"_s);

  QTRY_COMPARE(failures.count(), 1);
  QTRY_COMPARE(pathsOf(session.notes()), QStringList{u"other.md"_s});
}

void tst_Workspace::startWithTheLastNoteGoneShowsNoError() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n"));
  {
    Workspace earlier(data.path(), noteFormats(), thursdayMorning);
    QTRY_VERIFY(!earlier.repositoryId().isEmpty());
    earlier.setDocumentPath(u"a.md"_s);
    QTRY_COMPARE(earlier.documentPath(), u"a.md"_s);
  }
  QVERIFY(QFile::remove(data.filePath(*repository, u"a.md"_s)));

  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  QSignalSpy failures(&workspace, &Workspace::failed);

  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  QVERIFY(workerIsIdle(workspace));
  QCOMPARE(failures.count(), 0);
  QCOMPARE(workspace.documentPath(), QString());
}

void tst_Workspace::refreshClosesANoteThatWentAway() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  Session session(data);
  QTRY_COMPARE(session.notes().rowCount(), 1);
  session.workspace().setDocumentPath(u"a.md"_s);
  QTRY_COMPARE(session.workspace().documentPath(), u"a.md"_s);
  QVERIFY(QFile::remove(data.filePath(*repository, u"a.md"_s)));

  session.workspace().refresh();

  QTRY_COMPARE(session.workspace().documentPath(), QString());
}

void tst_Workspace::expiryStepsKeepTheSidebar() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  Session session(data);
  QTRY_VERIFY(!session.workspace().repositoryId().isEmpty());
  QVERIFY(workerIsIdle(session.workspace()));
  const QSignalSpy repositoryChanged(&session.workspace(),
                                     &Workspace::repositoryChanged);
  const QSignalSpy repositoriesChanged(&session.workspace(),
                                       &Workspace::repositoriesChanged);

  // Three steps of the spin box of the bin.
  const int last = defaultBinExpiryDays - 3;
  for (int days = defaultBinExpiryDays - 1; days >= last; --days) {
    session.workspace().setBinExpiryDays(days);
  }

  QTRY_COMPARE(session.workspace().binExpiryDays(), last);
  QCOMPARE(repositoryChanged.count(), 0);
  QCOMPARE(repositoriesChanged.count(), 0);
}

void tst_Workspace::folderLinkIsNoDestination() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Plans/a.md"_s, "# A\n"));
  QVERIFY(QFile::link(u"."_s, data.filePath(*repository, u"loop"_s)));
  Session session(data);
  DestinationModel destinations;
  const QAbstractItemModelTester tester(&destinations);
  destinations.setWorkspace(&session.workspace());
  QTRY_VERIFY(!session.workspace().repositoryId().isEmpty());

  destinations.setPaths({u"Plans/a.md"_s});
  destinations.setRepositoryId(session.workspace().repositoryId());

  QTRY_COMPARE(columnOf(destinations, DestinationModel::PathRole),
               (QStringList{QString(), u"Plans"_s}));
}

void tst_Workspace::recentListIsFullWithMissingFiles() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QStringList gone{u"gone 1.md"_s, u"gone 2.md"_s, u"gone 3.md"_s,
                         u"gone 4.md"_s, u"gone 5.md"_s};
  QVERIFY(data.put(*repository, u"kept.md"_s, "# Kept\n"));
  for (const QString &path : std::as_const(gone)) {
    QVERIFY(data.put(*repository, path, "# Gone\n"));
  }
  const TestClock time;
  Session session(data, time.clock());
  QTRY_COMPARE(session.notes().rowCount(), 6);
  const QStringList opened = QStringList{u"kept.md"_s} + gone;
  for (const QString &path : opened) {
    time.passDays(1);
    session.workspace().setDocumentPath(path);
    QTRY_COMPARE(session.workspace().documentPath(), path);
  }
  for (const QString &path : std::as_const(gone)) {
    QVERIFY(QFile::remove(data.filePath(*repository, path)));
  }
  QVERIFY(workerIsIdle(session.workspace()));

  const auto answer = session.workspace().recentNotes(5);

  QTRY_VERIFY(answer.isFinished());
  const auto recent = answer.result();
  QVERIFY2(recent, errorOf(recent).constData());
  QCOMPARE(recent->size(), 1);
  QCOMPARE(recent->value(0).path, u"kept.md"_s);
}

void tst_Workspace::saveListsNoFolders() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Plans/a.md"_s, "# A\n"));
  Session session(data);
  QTRY_COMPARE(session.notes().rowCount(), 1);
  DestinationModel destinations;
  const QAbstractItemModelTester tester(&destinations);
  destinations.setWorkspace(&session.workspace());
  destinations.setPaths({u"Plans/a.md"_s});
  QTRY_COMPARE(columnOf(destinations, DestinationModel::PathRole),
               (QStringList{QString(), u"Plans"_s}));
  const QSignalSpy resets(&destinations, &DestinationModel::modelReset);
  QSignalSpy saved(&session.workspace(), &Workspace::documentsChanged);

  std::ignore = saveDocument(session.workspace(), u"Plans/a.md"_s, "# B\n");

  QVERIFY(saved.wait());
  // The worker runs its tasks in order: a list of the folders ends first.
  const auto later = session.workspace().binItems();
  QTRY_VERIFY(later.isFinished());
  QCoreApplication::processEvents();
  QCOMPARE(resets.count(), 0);
}

void tst_Workspace::saveKeepsTheLinkLists() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "---\nbookmark: true\n---\n# A\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n[[a]]\n"));
  Session session(data);
  Workspace &workspace = session.workspace();
  QTRY_COMPARE(session.notes().rowCount(), 2);
  RecentNotesModel recent;
  BookmarkModel bookmarks;
  BacklinkModel backlinks;
  const std::array<WorkspaceModel *, 3> models{&recent, &bookmarks, &backlinks};
  for (WorkspaceModel *model : models) {
    model->setWorkspace(&workspace);
  }
  workspace.setDocumentPath(u"b.md"_s);
  QTRY_COMPARE(workspace.documentPath(), u"b.md"_s);
  workspace.setDocumentPath(u"a.md"_s);
  QTRY_COMPARE(workspace.documentPath(), u"a.md"_s);
  QTRY_COMPARE(recent.rowCount(), 2);
  QTRY_COMPARE(bookmarks.rowCount(), 1);
  QTRY_COMPARE(backlinks.rowCount(), 1);
  const auto settled = workspace.binItems();
  QTRY_VERIFY(settled.isFinished());
  QCoreApplication::processEvents();
  const QSignalSpy recentResets(&recent, &WorkspaceModel::modelReset);
  const QSignalSpy bookmarkResets(&bookmarks, &WorkspaceModel::modelReset);
  const QSignalSpy backlinkResets(&backlinks, &WorkspaceModel::modelReset);
  const QSignalSpy reloaded(&workspace, &Workspace::documentChanged);

  std::ignore =
      saveDocument(workspace, u"a.md"_s, "---\nbookmark: true\n---\n# A2\n");

  QTRY_COMPARE(reloaded.count(), 1);
  // The worker runs its tasks in order: the loads of the models end first.
  const auto later = workspace.binItems();
  QTRY_VERIFY(later.isFinished());
  QCoreApplication::processEvents();
  QCOMPARE(recentResets.count(), 0);
  QCOMPARE(bookmarkResets.count(), 0);
  QCOMPARE(backlinkResets.count(), 0);
}

void tst_Workspace::fragmentOfTheOpenDocumentNotifies() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\n## Part\n"));
  Session session(data);
  Workspace &workspace = session.workspace();
  QTRY_COMPARE(session.notes().rowCount(), 1);
  workspace.setDocumentPath(u"a.md"_s);
  QTRY_COMPARE(workspace.documentPath(), u"a.md"_s);
  const QMetaObject &meta = Workspace::staticMetaObject;
  const QMetaProperty fragment =
      meta.property(meta.indexOfProperty("documentFragment"));
  const QSignalSpy notified(&workspace, fragment.notifySignal());

  workspace.openDocument(u"a.md"_s, u"Part"_s);

  QCOMPARE(workspace.documentFragment(), u"Part"_s);
  QCOMPARE(notified.count(), 1);
}

// A link to a heading of the open note, followed while another note opens,
// was dropped: the other note opened.
void tst_Workspace::linkToTheOpenDocumentWinsOverAnOpenThatRuns() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\n## Part\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n"));
  Session session(data);
  Workspace &workspace = session.workspace();
  QTRY_COMPARE(session.notes().rowCount(), 2);
  workspace.setDocumentPath(u"a.md"_s);
  QTRY_COMPARE(workspace.documentPath(), u"a.md"_s);

  workspace.openDocument(u"b.md"_s, {});
  workspace.openDocument(u"a.md"_s, u"Part"_s);

  // The worker runs its tasks in order: both opens answer before this one.
  const auto later = workspace.binItems();
  QTRY_VERIFY(later.isFinished());
  QCoreApplication::processEvents();
  QCOMPARE(workspace.documentPath(), u"a.md"_s);
  QCOMPARE(workspace.documentFragment(), u"Part"_s);
}

void tst_Workspace::listShowsBeforeTheTextOfThePdfs() {
  const LaterFormat &pdf = laterFormat();
  pdf.reset();
  const auto release = qScopeGuard([&pdf] { pdf.reset(); });
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  for (int number = 0; number < 100; ++number) {
    QVERIFY(data.put(*repository, u"book %1.pdf"_s.arg(number), "zebracorn"));
  }
  pdf.hold();

  Session session(data, thursdayMorning, laterFormats());

  QTRY_COMPARE(session.notes().rowCount(), 100);
  QCOMPARE(hitsOf(session.workspace(), u"zebracorn"_s), 0);
}

void tst_Workspace::saveDoesNotWaitForAPdf() {
  const LaterFormat &pdf = laterFormat();
  pdf.reset();
  const auto release = qScopeGuard([&pdf] { pdf.reset(); });
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, "zebracorn"));
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  pdf.hold();
  Session session(data, thursdayMorning, laterFormats());
  QTRY_COMPARE(pdf.started(), 1);

  auto saved =
      saveDocument(session.workspace(), u"note.md"_s, "# Note\n\nSaved.\n");

  QTRY_VERIFY(saved.isFinished());
  QVERIFY(saved.result().value_or(false));
  QCOMPARE(hitsOf(session.workspace(), u"zebracorn"_s), 0);
}

void tst_Workspace::syncDoesNotStopThePass() {
  const LaterFormat &pdf = laterFormat();
  pdf.reset();
  const auto release = qScopeGuard([&pdf] { pdf.reset(); });
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, "zebracorn"));
  pdf.hold();
  Session session(data, thursdayMorning, laterFormats());
  QTRY_COMPARE(pdf.started(), 1);

  session.workspace().afterSync(repository->id, {u"note.md"_s});
  QVERIFY(workerIsIdle(session.workspace()));
  pdf.release();

  QTRY_COMPARE(hitsOf(session.workspace(), u"zebracorn"_s), 1);
  QCOMPARE(pdf.cancelled(), 0);
}

void tst_Workspace::pendingFilesGoOnAfterARestart() {
  const LaterFormat &pdf = laterFormat();
  pdf.reset();
  const auto release = qScopeGuard([&pdf] { pdf.reset(); });
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  for (int number = 1; number <= 3; ++number) {
    QVERIFY(data.put(*repository, u"book %1.pdf"_s.arg(number), "zebracorn"));
  }
  pdf.hold();
  {
    const Session first(data, thursdayMorning, laterFormats());
    QTRY_COMPARE(pdf.started(), 1);
  }
  pdf.release();

  Session session(data, thursdayMorning, laterFormats());

  QTRY_COMPARE(hitsOf(session.workspace(), u"zebracorn"_s), 3);
}

void tst_Workspace::endWaitsForTheReadOfTheRepositoryBefore() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto papers = data.addRepository(u"Papers"_s);
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(papers, errorOf(papers).constData());
  QVERIFY2(notes, errorOf(notes).constData());
  QVERIFY(data.put(*papers, u"book.pdf"_s, "zebracorn"));
  QVERIFY(data.put(*notes, u"book.pdf"_s, "zebracorn"));
  const LaterFormat &pdf = laterFormat();
  pdf.reset();
  const auto resetPdf = qScopeGuard([&pdf] { pdf.reset(); });
  // The read does not see its cancel: it ends 300 ms after it starts.
  pdf.hold(300ms, false);
  {
    Session session(data, thursdayMorning, laterFormats());
    QTRY_COMPARE(pdf.started(), 1);
    const QString open = session.workspace().repositoryId();
    const QString other = open == papers->id.toString(QUuid::WithoutBraces)
                              ? notes->id.toString(QUuid::WithoutBraces)
                              : papers->id.toString(QUuid::WithoutBraces);

    session.workspace().setRepositoryId(other);
  }

  QCOMPARE(pdf.running(), 0);
}

QTEST_GUILESS_MAIN(tst_Workspace)
#include "tst_workspace.moc"
