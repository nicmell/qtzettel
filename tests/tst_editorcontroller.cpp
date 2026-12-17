#include "appconfiguration.h"
#include "appdata.h"
#include "editorcontroller.h"
#include "noteformats.h"
#include "notesession.h"
#include "repositoryconfig.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

// A workspace on a data folder, and an editor of its open note in a TextEdit
// that is read-only when the controller is, as in NoteEditor.qml.
class Editing {
public:
  explicit Editing(const AppData &data)
      : m_workspace(data.path(), noteFormats(), thursdayMorning),
        m_configuration(data.configurationPath()) {
    m_configuration.setAutoSavePause(20);
    m_component.setData("import QtQuick\n"
                        "TextEdit {\n"
                        "    property QtObject controller\n"
                        "    readOnly: controller?.readOnly ?? false\n"
                        "}\n"_ba,
                        QUrl());
    m_text.reset(qobject_cast<QQuickItem *>(m_component.create()));
    m_session.setWorkspace(&m_workspace);
    m_controller.setSession(&m_session);
    m_controller.setConfiguration(&m_configuration);
    m_controller.setEditor(m_text.get());
    m_text->setProperty("controller",
                        QVariant::fromValue<QObject *>(&m_controller));
  }

  Workspace &workspace() { return m_workspace; }
  NoteSession &session() { return m_session; }
  AppConfiguration &configuration() { return m_configuration; }
  EditorController &controller() { return m_controller; }
  [[nodiscard]] QQuickItem *text() const { return m_text.get(); }

  // Opens the note at `path` of the open repository in edit mode.
  [[nodiscard]] bool open(const QString &path) {
    if (!QTest::qWaitFor(
            [this] { return !m_workspace.repositoryId().isEmpty(); })) {
      return false;
    }
    m_workspace.setDocumentPath(path);
    if (!QTest::qWaitFor([this, &path] { return m_session.path() == path; })) {
      return false;
    }
    m_controller.setActive(true);
    return true;
  }

  [[nodiscard]] QString shown() const {
    return m_text ? m_text->property("text").toString() : QString();
  }

  // Shows the TextEdit in a window, with the focus for the keys.
  [[nodiscard]] QQuickWindow *showText() {
    m_window = std::make_unique<QQuickWindow>();
    m_text->setParentItem(m_window->contentItem());
    m_window->show();
    if (!QTest::qWaitForWindowExposed(m_window.get())) {
      return nullptr;
    }
    m_text->forceActiveFocus();
    return m_text->hasActiveFocus() ? m_window.get() : nullptr;
  }

  // Types `text` at `position`, as the user does.
  bool type(int position, const QString &text) {
    return QMetaObject::invokeMethod(
        m_text.get(), "insert", Q_ARG(int, position), Q_ARG(QString, text));
  }

private:
  Workspace m_workspace;
  AppConfiguration m_configuration;
  NoteSession m_session;
  QQmlEngine m_engine;
  QQmlComponent m_component{&m_engine};
  std::unique_ptr<QQuickWindow> m_window;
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

QStringList conflictCopiesIn(const AppData &data,
                             const Repository &repository) {
  return QDir(data.filePath(repository, {}))
      .entryList({u"* (conflict *"_s}, QDir::Files);
}

} // namespace

class tst_EditorController : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void saveAfterASyncChangeMakesAConflictCopy();
  void cleanEditorLoadsAnOutsideChange();
  void switchOfRepositoryKeepsUnsavedText();
  void cursorReturnsToTheLastEditPosition();
  void lockStateSurvivesAReopen();
  void autoSaveOffSavesOnLeaveOnly();
  void saveKeepsTheUndoHistory();
  void openWithoutAChangeWritesNothing();
  void triggersOffFireNothing();
  void extractPutsALinkInPlaceOfTheSelection();
  void regexReplaceWithEmptyTextRemovesTheMatches();
  void textTypedDuringAConflictingSaveIsSaved();
  void textTypedDuringASwitchOfRepositoryStaysInItsRepository();
  void textTypedBeforeARenameGoesToTheNewName();
  void textTypedBeforeAMoveGoesWithTheNote();
  void conflictCopyOfALeftNoteShowsAMessage();
  void conflictOfASaveAfterTheSwitchGoesToTheWorkspace();
  void keyTypedDuringTheOpenGoesToTheShownNote();
  void keyTypedDuringTheReadChangesNoNote();
  void saveWithABrokenConfigurationWritesTheNote();
  void failedReadOfTheNextNoteStaysOnTheNote();
  void largeNoteDrawsOnlyTheLinesThatShow();
};

void tst_EditorController::init() { QTest::failOnWarning(); }

void tst_EditorController::saveAfterASyncChangeMakesAConflictCopy() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  Editing editing(data);
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(editing.type(0, u"mine "_s));
  QVERIFY(data.put(*repository, u"note.md"_s, "theirs\n",
                   thursdayMorning().addDays(1)));
  // As a sync does, the workspace reads the note again.
  editing.workspace().refresh();
  QTRY_COMPARE(editing.session().text(), u"theirs\n"_s);

  editing.controller().save();

  QTRY_COMPARE(editing.controller().state(), DocumentSaver::State::Conflict);
  QCOMPARE(contentOf(data.filePath(*repository, u"note.md"_s)), "theirs\n"_ba);
  QCOMPARE(conflictCopiesIn(data, *repository),
           QStringList{editing.controller().conflictCopy()});
  QCOMPARE(contentOf(
               data.filePath(*repository, editing.controller().conflictCopy())),
           "mine first\n"_ba);
}

void tst_EditorController::cleanEditorLoadsAnOutsideChange() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  Editing editing(data);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(data.put(*repository, u"note.md"_s, "second\n",
                   thursdayMorning().addDays(1)));

  editing.workspace().refresh();

  QTRY_COMPARE(editing.shown(), u"second\n"_s);
  QVERIFY(editing.type(0, u"more "_s));
  QTRY_COMPARE(contentOf(data.filePath(*repository, u"note.md"_s)),
               "more second\n"_ba);
  QVERIFY(conflictCopiesIn(data, *repository).isEmpty());
}

void tst_EditorController::switchOfRepositoryKeepsUnsavedText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"note.md"_s, "first\n"));
  Editing editing(data);
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(editing.type(0, u"typed "_s));
  const QString archiveId = archive->id.toString(QUuid::WithoutBraces);

  editing.workspace().setRepositoryId(archiveId);

  QTRY_COMPARE(editing.workspace().repositoryId(), archiveId);
  QVERIFY(workerIsIdle(editing.workspace()));
  QCOMPARE(contentOf(data.filePath(*notes, u"note.md"_s)), "typed first\n"_ba);
  QVERIFY(!QFileInfo::exists(data.filePath(*archive, u"note.md"_s)));
}

void tst_EditorController::cursorReturnsToTheLastEditPosition() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "alpha beta\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n"));
  Editing editing(data);
  QVERIFY(editing.open(u"a.md"_s));
  QTRY_COMPARE(editing.shown(), u"alpha beta\n"_s);
  QVERIFY(editing.text()->setProperty("cursorPosition", 6));
  QVERIFY(editing.open(u"b.md"_s));
  QTRY_COMPARE(editing.shown(), u"# B\n"_s);

  QVERIFY(editing.open(u"a.md"_s));

  QTRY_COMPARE(editing.shown(), u"alpha beta\n"_s);
  QCOMPARE(editing.text()->property("cursorPosition").toInt(), 6);
}

void tst_EditorController::lockStateSurvivesAReopen() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n"));
  Editing editing(data);
  QVERIFY(editing.open(u"a.md"_s));
  QTRY_COMPARE(editing.shown(), u"# A\n"_s);
  editing.controller().setLocked(true);
  QVERIFY(editing.open(u"b.md"_s));
  QTRY_COMPARE(editing.shown(), u"# B\n"_s);
  QVERIFY(!editing.controller().isLocked());

  QVERIFY(editing.open(u"a.md"_s));

  QTRY_COMPARE(editing.shown(), u"# A\n"_s);
  QVERIFY(editing.controller().isLocked());
  QVERIFY(editing.controller().isReadOnly());
}

void tst_EditorController::autoSaveOffSavesOnLeaveOnly() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  Editing editing(data);
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(editing.type(0, u"typed "_s));
  // Ten pauses of the auto-save.
  QTest::qWait(10 * editing.configuration().autoSavePause());
  QVERIFY(workerIsIdle(editing.workspace()));
  QCOMPARE(contentOf(data.filePath(*repository, u"note.md"_s)), "first\n"_ba);

  editing.controller().setActive(false);

  QTRY_COMPARE(contentOf(data.filePath(*repository, u"note.md"_s)),
               "typed first\n"_ba);
}

void tst_EditorController::saveKeepsTheUndoHistory() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  Editing editing(data);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(editing.type(0, u"typed "_s));
  QTRY_COMPARE(contentOf(data.filePath(*repository, u"note.md"_s)),
               "typed first\n"_ba);
  QVERIFY(workerIsIdle(editing.workspace()));

  QVERIFY(QMetaObject::invokeMethod(editing.text(), "undo"));

  QCOMPARE(editing.shown(), u"first\n"_s);
}

void tst_EditorController::openWithoutAChangeWritesNothing() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QDateTime written = thursdayMorning().addDays(-1);
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n", written));
  Editing editing(data);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);

  editing.workspace().setDocumentPath({});

  QTRY_VERIFY(editing.workspace().documentPath().isEmpty());
  QVERIFY(workerIsIdle(editing.workspace()));
  QCOMPARE(QFileInfo(data.filePath(*repository, u"note.md"_s)).lastModified(),
           written);
}

void tst_EditorController::triggersOffFireNothing() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Text\n"));
  Editing editing(data);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"Text\n"_s);
  QSignalSpy triggers(&editing.controller(), &EditorController::triggered);
  editing.configuration().setTriggers(false);

  QVERIFY(editing.type(4, u"["_s));
  QVERIFY(editing.type(5, u"["_s));

  QCOMPARE(triggers.count(), 0);
  editing.configuration().setTriggers(true);
  QVERIFY(editing.type(6, u"["_s));
  QCOMPARE(triggers.count(), 1);
}

void tst_EditorController::extractPutsALinkInPlaceOfTheSelection() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Intro\nMove this\nEnd\n"));
  Editing editing(data);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"Intro\nMove this\nEnd\n"_s);
  QVERIFY(QMetaObject::invokeMethod(editing.text(), "select", Q_ARG(int, 6),
                                    Q_ARG(int, 15)));

  editing.controller().extract(u"Moved"_s);

  QTRY_COMPARE(editing.shown(), u"Intro\n[[Moved]]\nEnd\n"_s);
  QCOMPARE(contentOf(data.filePath(*repository, u"Moved.md"_s)),
           "Move this"_ba);
}

void tst_EditorController::regexReplaceWithEmptyTextRemovesTheMatches() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "a1 b22 c333\n"));
  Editing editing(data);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"a1 b22 c333\n"_s);

  editing.controller().replaceAll(u"\\d+"_s, true, QString());

  QCOMPARE(editing.shown(), u"a b c\n"_s);
}

void tst_EditorController::textTypedDuringAConflictingSaveIsSaved() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  Editing editing(data);
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(editing.type(0, u"mine "_s));
  QVERIFY(data.put(*repository, u"note.md"_s, "theirs\n",
                   thursdayMorning().addDays(1)));
  editing.workspace().refresh();
  QTRY_COMPARE(editing.session().text(), u"theirs\n"_s);
  editing.controller().save();
  // While the save is on its way.
  QVERIFY(editing.type(0, u"more "_s));
  QTRY_COMPARE(editing.controller().state(), DocumentSaver::State::Conflict);

  editing.workspace().setDocumentPath({});

  QVERIFY(workerIsIdle(editing.workspace()));
  const QStringList copies = conflictCopiesIn(data, *repository);
  QVERIFY(std::ranges::any_of(copies, [&data,
                                       &repository](const QString &copy) {
    return contentOf(data.filePath(*repository, copy)) == "more mine first\n";
  }));
}

void tst_EditorController::
    textTypedDuringASwitchOfRepositoryStaysInItsRepository() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"note.md"_s, "first\n"));
  Editing editing(data);
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(editing.type(0, u"typed "_s));
  const QString archiveId = archive->id.toString(QUuid::WithoutBraces);
  editing.workspace().setRepositoryId(archiveId);

  // Before the switch ends.
  QVERIFY(editing.type(0, u"more "_s));

  QTRY_COMPARE(editing.workspace().repositoryId(), archiveId);
  QVERIFY(workerIsIdle(editing.workspace()));
  QCOMPARE(contentOf(data.filePath(*notes, u"note.md"_s)),
           "more typed first\n"_ba);
  QCOMPARE(QDir(data.filePath(*archive, {})).entryList(QDir::Files),
           QStringList());
}

void tst_EditorController::textTypedBeforeARenameGoesToTheNewName() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  Editing editing(data);
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(editing.type(0, u"typed "_s));

  editing.workspace().rename({.path = u"note.md"_s, .newName = u"renamed"_s});

  QTRY_COMPARE(editing.workspace().documentPath(), u"renamed.md"_s);
  QVERIFY(workerIsIdle(editing.workspace()));
  QCOMPARE(contentOf(data.filePath(*repository, u"renamed.md"_s)),
           "typed first\n"_ba);
  QCOMPARE(QDir(data.filePath(*repository, {})).entryList(QDir::Files),
           QStringList{u"renamed.md"_s});
}

void tst_EditorController::textTypedBeforeAMoveGoesWithTheNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Plans/note.md"_s, "first\n"));
  QVERIFY(QDir().mkpath(data.filePath(*repository, u"Done"_s)));
  Editing editing(data);
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"Plans/note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(editing.type(0, u"typed "_s));

  editing.workspace().transfer({.paths = {u"Plans/note.md"_s},
                                .repository = repository->id,
                                .folder = u"Done"_s,
                                .mode = Transfer::Mode::Move});

  QTRY_COMPARE(editing.workspace().documentPath(), u"Done/note.md"_s);
  QVERIFY(workerIsIdle(editing.workspace()));
  QCOMPARE(contentOf(data.filePath(*repository, u"Done/note.md"_s)),
           "typed first\n"_ba);
  QCOMPARE(QDir(data.filePath(*repository, u"Plans"_s)).entryList(QDir::Files),
           QStringList());
}

void tst_EditorController::conflictCopyOfALeftNoteShowsAMessage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  QVERIFY(data.put(*repository, u"other.md"_s, "# Other\n"));
  Editing editing(data);
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QVERIFY(editing.type(0, u"mine "_s));
  QVERIFY(data.put(*repository, u"note.md"_s, "theirs\n",
                   thursdayMorning().addDays(1)));
  editing.workspace().refresh();
  QTRY_COMPARE(editing.session().text(), u"theirs\n"_s);
  QSignalSpy messages(&editing.controller(), &EditorController::notified);

  editing.workspace().setDocumentPath(u"other.md"_s);

  QTRY_COMPARE(editing.workspace().documentPath(), u"other.md"_s);
  QVERIFY(workerIsIdle(editing.workspace()));
  const QStringList copies = conflictCopiesIn(data, *repository);
  QCOMPARE(copies.size(), 1);
  QCOMPARE(messages.count(), 1);
  QVERIFY(messages.constFirst().constFirst().toString().contains(
      copies.constFirst()));
}

// After the switch, the window may show the view of another format, and the
// owner of the saver no longer shows its messages.
void tst_EditorController::conflictOfASaveAfterTheSwitchGoesToTheWorkspace() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  QVERIFY(data.put(*repository, u"other.md"_s, "# Other\n"));
  Editing editing(data);
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  const auto pause = std::make_shared<QSemaphore>();
  const auto hold = std::make_shared<QSemaphore>();
  const auto resume = qScopeGuard([pause, hold] {
    pause->release();
    hold->release();
  });
  editing.workspace().runOnWorker([pause] { pause->acquire(); });
  editing.workspace().setDocumentPath(u"other.md"_s);
  // The saver sends this change at documentChanged.
  QVERIFY(editing.type(0, u"mine "_s));
  editing.workspace().runOnWorker([hold] { hold->acquire(); });
  pause->release();
  QTRY_COMPARE(editing.workspace().documentPath(), u"other.md"_s);
  QVERIFY(data.put(*repository, u"note.md"_s, "theirs\n",
                   thursdayMorning().addDays(1)));
  QSignalSpy toWorkspace(&editing.workspace(), &Workspace::notified);
  QSignalSpy toOwner(&editing.controller(), &EditorController::notified);

  hold->release();

  QVERIFY(workerIsIdle(editing.workspace()));
  QTRY_COMPARE(toWorkspace.count(), 1);
  const QStringList copies = conflictCopiesIn(data, *repository);
  QCOMPARE(copies.size(), 1);
  QVERIFY(toWorkspace.constFirst().constFirst().toString().contains(
      copies.constFirst()));
  QCOMPARE(toOwner.count(), 0);
}

void tst_EditorController::keyTypedDuringTheOpenGoesToTheShownNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "first\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "second\n"));
  Editing editing(data);
  // The save of the change of document is the only one.
  editing.configuration().setAutoSave(false);
  QVERIFY(editing.open(u"a.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QQuickWindow *window = editing.showText();
  QVERIFY(window);
  const auto pause = std::make_shared<QSemaphore>();
  const auto resume = qScopeGuard([pause] { pause->release(); });
  // The worker reads the index row of b.md after the key.
  editing.workspace().runOnWorker([pause] { pause->acquire(); });
  editing.workspace().setDocumentPath(u"b.md"_s);

  QTest::keyClick(window, 'x');

  pause->release();
  QTRY_COMPARE(editing.session().path(), u"b.md"_s);
  QVERIFY(workerIsIdle(editing.workspace()));
  QCOMPARE(contentOf(data.filePath(*repository, u"a.md"_s)), "xfirst\n"_ba);
  QCOMPARE(contentOf(data.filePath(*repository, u"b.md"_s)), "second\n"_ba);
  QCOMPARE(conflictCopiesIn(data, *repository), QStringList());
}

void tst_EditorController::keyTypedDuringTheReadChangesNoNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "first\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "second\n"));
  Editing editing(data);
  // Edit mode stays on when b.md opens.
  editing.configuration().setOpensInEditMode(true);
  QVERIFY(editing.open(u"a.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  QQuickWindow *window = editing.showText();
  QVERIFY(window);
  const auto pause = std::make_shared<QSemaphore>();
  const auto resume = qScopeGuard([pause] { pause->release(); });
  editing.workspace().setDocumentPath(u"b.md"_s);
  // The worker reads b.md after the key.
  editing.workspace().runOnWorker([pause] { pause->acquire(); });
  QTRY_COMPARE(editing.workspace().documentPath(), u"b.md"_s);

  QTest::keyClick(window, 'x');

  pause->release();
  QTRY_COMPARE(editing.shown(), u"second\n"_s);
  QVERIFY(workerIsIdle(editing.workspace()));
  QCOMPARE(contentOf(data.filePath(*repository, u"a.md"_s)), "first\n"_ba);
  QCOMPARE(contentOf(data.filePath(*repository, u"b.md"_s)), "second\n"_ba);
  QCOMPARE(conflictCopiesIn(data, *repository), QStringList());
}

void tst_EditorController::saveWithABrokenConfigurationWritesTheNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  Editing editing(data);
  QVERIFY(editing.open(u"note.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  // As a bad hand edit or a sync leaves it.
  QVERIFY(data.put(*repository, RepositoryConfig::filePath(), "[1, 2]"));
  const auto config =
      RepositoryConfig::load(editing.workspace().repositoryUrl(repository->id));
  QVERIFY(!config);
  QSignalSpy failures(&editing.workspace(), &Workspace::failed);

  QVERIFY(editing.type(0, u"typed "_s));

  QTRY_COMPARE(contentOf(data.filePath(*repository, u"note.md"_s)),
               "typed first\n"_ba);
  QTRY_VERIFY(!failures.isEmpty());
  QCOMPARE(failures.first().first().toString(), config.error());
}

void tst_EditorController::failedReadOfTheNextNoteStaysOnTheNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "first\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "second\n"));
  Editing editing(data);
  QVERIFY(editing.open(u"a.md"_s));
  QTRY_COMPARE(editing.shown(), u"first\n"_s);
  const QString title = editing.workspace().documentTitle();
  const QString unreadable = data.filePath(*repository, u"b.md"_s);
  QVERIFY(QFile::setPermissions(unreadable, {}));
  const auto readable = qScopeGuard([&unreadable] {
    QFile::setPermissions(unreadable, QFile::ReadOwner | QFile::WriteOwner);
  });
  QSignalSpy failures(&editing.workspace(), &Workspace::failed);

  editing.workspace().setDocumentPath(u"b.md"_s);

  QTRY_COMPARE(failures.count(), 1);
  QTRY_COMPARE(editing.workspace().documentPath(), u"a.md"_s);
  QCOMPARE(editing.workspace().documentTitle(), title);
  QVERIFY(!editing.controller().isReadOnly());
}

void tst_EditorController::largeNoteDrawsOnlyTheLinesThatShow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QByteArray line = "A line of a long note.\n";
  QVERIFY(data.put(*repository, u"long.md"_s, line.repeated(1000)));
  Editing editing(data);

  QVERIFY(editing.open(u"long.md"_s));

  QTRY_COMPARE(editing.shown().size(), line.size() * 1000);
  QVERIFY(editing.text()->flags().testFlag(QQuickItem::ItemObservesViewport));
}

QTEST_MAIN(tst_EditorController)
#include "tst_editorcontroller.moc"
