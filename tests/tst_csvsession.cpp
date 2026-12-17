#include "appconfiguration.h"
#include "appdata.h"
#include "csvdocumentformat.h"
#include "csvformat.h"
#include "csvsession.h"
#include "csvtablemodel.h"
#include "formatregistry.h"
#include "markdownformat.h"
#include "repository.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QByteArray>
#include <QClipboard>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFuture>
#include <QGuiApplication>
#include <QItemSelectionModel>
#include <QModelIndexList>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QTime>
#include <QUuid>
#include <QVariantMap>

#include <algorithm>
#include <expected>
#include <memory>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

FormatRegistry csvFormats() {
  FormatRegistry formats;
  // Two formats with other extensions: nothing can refuse them.
  std::ignore = formats.add(std::make_unique<MarkdownFormat>());
  std::ignore = formats.add(std::make_unique<CsvDocumentFormat>());
  return formats;
}

// A workspace with the format CSV on a data folder, and the session of its
// open table. The automatic save is off.
class Fixture {
public:
  explicit Fixture(const AppData &data)
      : m_workspace(data.path(), m_formats, thursdayMorning),
        m_configuration(data.configurationPath()) {
    m_configuration.setAutoSave(false);
    m_session.setConfiguration(&m_configuration);
    m_session.setWorkspace(&m_workspace);
  }

  Workspace &workspace() { return m_workspace; }
  AppConfiguration &configuration() { return m_configuration; }
  CsvSession &session() { return m_session; }
  CsvTableModel &model() { return *m_session.model(); }
  [[nodiscard]] QUuid repository() const {
    return QUuid::fromString(m_workspace.repositoryId());
  }

  // Opens `path`, and waits for the session to take its read.
  bool open(const QString &path) {
    if (!QTest::qWaitFor(
            [this] { return !m_workspace.repositoryId().isEmpty(); })) {
      return false;
    }
    m_workspace.setDocumentPath(path);
    return QTest::qWaitFor([this, &path] { return m_session.path() == path; });
  }

  // Waits for the work on the worker thread before the call, and for its
  // answers on this thread.
  bool settle() {
    QFuture<std::expected<bool, QString>> done = m_workspace.work<bool>(
        repository(),
        [](DocumentWork &) -> std::expected<bool, QString> { return true; });
    if (!QTest::qWaitFor([&done] { return done.isFinished(); })) {
      return false;
    }
    QTest::qWait(0);
    return true;
  }

  // Writes `bytes` as the other device of a sync, tells the workspace, and
  // waits for each documentChanged that follows and for the reads of the
  // session.
  bool syncWrites(const QString &path, const QByteArray &bytes) {
    QFuture<std::expected<bool, QString>> written =
        saveDocument(m_workspace, path, bytes);
    if (!QTest::qWaitFor([&written] { return written.isFinished(); }) ||
        !written.result()) {
      return false;
    }
    QSignalSpy reloaded(&m_workspace, &Workspace::documentChanged);
    m_workspace.afterSync(repository(), {path});
    if (!reloaded.wait()) {
      return false;
    }
    // The workspace reads the document again after its index, two trips
    // through the worker later.
    for (int quiet = 0; quiet < 2;) {
      const qsizetype seen = reloaded.size();
      if (!settle()) {
        return false;
      }
      quiet = reloaded.size() == seen ? quiet + 1 : 0;
    }
    return true;
  }

private:
  FormatRegistry m_formats = csvFormats();
  Workspace m_workspace;
  AppConfiguration m_configuration;
  CsvSession m_session;
};

// The repository "Notes" of `data`, with the file `path` that holds `bytes`.
std::expected<Repository, QString>
withFile(const AppData &data, const QString &path, const QByteArray &bytes) {
  const auto repository = data.addRepository(u"Notes"_s);
  if (!repository) {
    return std::unexpected(repository.error());
  }
  if (!data.put(*repository, path, bytes)) {
    return std::unexpected(u"No write of %1"_s.arg(path));
  }
  return *repository;
}

QStringList conflictCopiesIn(const AppData &data,
                             const Repository &repository) {
  return QDir(data.filePath(repository, {}))
      .entryList({u"*(conflict*"_s}, QDir::Files);
}

} // namespace

class tst_CsvSession : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void newTableOpensWithThreeColumns();
  void openCellIsSavedAtASwitchOfDocument();
  void anotherCellKeepsTheText();
  void timedSaveLeavesTheOpenCell();
  void openCellKeepsItsRecordAfterASync();
  void openCellIsSavedBeforeASync();
  void saveBeforeASyncKeepsTheCellOpen();
  void readAfterASyncPutsNoTextInAnotherRow();
  void openWithNoEditWritesNothing();
  void syncWithAnUnsavedEditMakesACopy();
  void syncWithNoEditKeepsTheCurrentCell();
  void syncDuringAnEditShowsAfterEscape();
  void refusedValueStaysInItsCell();
  void headerOnRenamesTheColumn();
  void fileOver50MiBSaysSo();
  void tableIsReadOnlyWhileTheNextFileReads();
  void changeOfSeparatorKeepsTheEdit();
  void changeOfFormatWritesNothing();
  void fileWithAnErrorIsReadOnly();
  void keptFormatOpensAgain();
  void keptFormatGoesWithARename();
  void keptFormatWithAnErrorIsDropped();
  void failedSaveKeepsTheFormat();
  void movedColumnIsInTheFile();
  void commandTakesTheOpenCell();
  void copyGivesTabsAndRows();
  void refusedTextStopsTheCommand();
  void pasteOfOneValueReplacesTheCell();
  void addedRowIsSelectedInTheGrid();
  void deletedRowsComeBackSelected();
  void convertLeavesTheFileAlone();
  void convertNamesTheCellThatDoesNotFit();
  void convertRefusesANameInUse();
  void menuOfASelectedRowKeepsTheSelection();
  void menuOfAColumnSelectsIt();
  void commandTakesTheRowThatShowsSelected();
  void waitingReadDoesNotHideTheNextFile();
  void commandsAfterSelectAllAreQuick();
  void refusedTextAtASwitchSaysSo();
  void renameAfterARefusedTextDoesNothing();
  void menuOfACellInSelectedRowsAddsAColumnThere();
  void syncDuringAnEditShowsAfterTheSameText();
  void syncDuringAnEditShowsAfterItsUndo();
};

void tst_CsvSession::newTableOpensWithThreeColumns() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QTRY_VERIFY(!fixture.workspace().repositoryId().isEmpty());

  fixture.workspace().createDocument(
      {.formatId = u"csv"_s, .folder = {}, .title = u"Budget"_s});

  QTRY_COMPARE(fixture.session().path(), u"Budget.csv"_s);
  QCOMPARE(fixture.model().rowCount(), 1);
  QCOMPARE(fixture.model().columnCount(), 3);
  QCOMPARE(fixture.model().headerData(2, Qt::Horizontal).toString(), u"C"_s);
  QCOMPARE(contentOf(data.filePath(*repository, u"Budget.csv"_s)), ",,\n"_ba);
}

void tst_CsvSession::openCellIsSavedAtASwitchOfDocument() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "x\n"));
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  fixture.session().openCell(0, 0);
  fixture.session().setTyped(u"z"_s);

  fixture.workspace().setDocumentPath(u"note.md"_s);

  QTRY_COMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
               "a,b\nz,2\n"_ba);
}

void tst_CsvSession::anotherCellKeepsTheText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.openCell(0, 0);
  session.setTyped(u"x"_s);

  session.openCell(0, 1);
  session.setTyped(u"y"_s);
  QVERIFY(session.commitCell());

  QCOMPARE(fixture.model().index(0, 0).data().toString(), u"x"_s);
  QCOMPARE(fixture.model().index(0, 1).data().toString(), u"y"_s);
}

void tst_CsvSession::timedSaveLeavesTheOpenCell() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  const QString file = data.filePath(*repository, u"table.csv"_s);
  Fixture fixture(data);
  fixture.configuration().setAutoSave(true);
  fixture.configuration().setAutoSavePause(10);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  QVERIFY(fixture.model().setData(fixture.model().index(0, 1), u"q"_s));
  session.openCell(0, 0);
  session.setTyped(u"ha"_s);

  QTRY_COMPARE(contentOf(file), "a,b\n1,q\n"_ba);
  QVERIFY(session.isCellOpen());
  QCOMPARE(session.typed(), u"ha"_s);

  session.dropCell();
  session.save();
  QVERIFY(fixture.settle());
  QCOMPARE(contentOf(file), "a,b\n1,q\n"_ba);
}

void tst_CsvSession::openCellKeepsItsRecordAfterASync() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n3,4\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  const QFuture<void> before =
      fixture.workspace().beforeSync(fixture.repository());
  QTRY_VERIFY(before.isFinished());
  session.openCell(1, 0);
  session.setTyped(u"x"_s);

  QVERIFY(fixture.syncWrites(u"table.csv"_s, "a,b\n0,0\n1,2\n3,4\n"_ba));
  QVERIFY(fixture.settle());
  QVERIFY(session.commitCell());
  session.save();
  QVERIFY(fixture.settle());

  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "a,b\n0,0\n1,2\n3,4\n"_ba);
  const QStringList copies = conflictCopiesIn(data, *repository);
  QCOMPARE(copies.size(), 1);
  QCOMPARE(contentOf(data.filePath(*repository, copies.first())),
           "a,b\n1,2\nx,4\n"_ba);
}

void tst_CsvSession::saveBeforeASyncKeepsTheCellOpen() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  const QString file = data.filePath(*repository, u"table.csv"_s);
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.openCell(0, 0);
  session.setTyped(u"x"_s);

  const QFuture<void> before =
      fixture.workspace().beforeSync(fixture.repository());
  QTRY_VERIFY(before.isFinished());

  QCOMPARE(contentOf(file), "a,b\nx,2\n"_ba);
  QVERIFY(session.isCellOpen());
  QCOMPARE(session.typed(), u"x"_s);
  session.setTyped(u"xy"_s);
  QVERIFY(session.commitCell());
  session.save();
  QVERIFY(fixture.settle());
  QCOMPARE(contentOf(file), "a,b\nxy,2\n"_ba);
}

void tst_CsvSession::readAfterASyncPutsNoTextInAnotherRow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n3,4\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.openCell(1, 0);
  session.setTyped(u"x"_s);
  const QFuture<void> before =
      fixture.workspace().beforeSync(fixture.repository());
  QTRY_VERIFY(before.isFinished());

  QVERIFY(fixture.syncWrites(u"table.csv"_s, "a,b\n0,0\n1,2\nx,4\n"_ba));
  QTRY_COMPARE(fixture.model().rowCount(), 3);
  session.setTyped(u"xy"_s);
  QVERIFY(session.commitCell());
  session.save();
  QVERIFY(fixture.settle());

  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "a,b\n0,0\n1,2\nx,4\n"_ba);
}

void tst_CsvSession::openCellIsSavedBeforeASync() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  fixture.session().openCell(0, 0);
  fixture.session().setTyped(u"x"_s);

  const QFuture<void> before =
      fixture.workspace().beforeSync(fixture.repository());

  QTRY_VERIFY(before.isFinished());
  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "a,b\nx,2\n"_ba);
}

void tst_CsvSession::openWithNoEditWritesNothing() {
  const QByteArray bytes = "\"Name\", Qty\r\n apple ,\"3\"\r\npear"_ba;
  const QDateTime modified(QDate(2025, 1, 2), QTime(3, 4));
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"table.csv"_s, bytes, modified));
  const QString file = data.filePath(*repository, u"table.csv"_s);
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();

  session.openCell(0, 0);
  QVERIFY(session.commitCell());
  session.openCell(0, 1);
  session.openCell(1, 0);
  session.save();
  fixture.workspace().setDocumentPath({});
  QVERIFY(fixture.settle());

  QCOMPARE(contentOf(file), bytes);
  QCOMPARE(QFileInfo(file).lastModified(), modified);
}

void tst_CsvSession::syncWithAnUnsavedEditMakesACopy() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  QVERIFY(fixture.model().setData(fixture.model().index(0, 0), u"x"_s));

  QVERIFY(fixture.syncWrites(u"table.csv"_s, "a,b\n1,9\n"_ba));
  QVERIFY(fixture.settle());
  fixture.session().save();
  QVERIFY(fixture.settle());

  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "a,b\n1,9\n"_ba);
  const QStringList copies = conflictCopiesIn(data, *repository);
  QCOMPARE(copies.size(), 1);
  QCOMPARE(contentOf(data.filePath(*repository, copies.first())),
           "a,b\nx,2\n"_ba);
}

void tst_CsvSession::syncWithNoEditKeepsTheCurrentCell() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n3,4\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  fixture.session().selection()->setCurrentIndex(fixture.model().index(1, 1),
                                                 QItemSelectionModel::NoUpdate);

  QVERIFY(fixture.syncWrites(u"table.csv"_s, "a,b\n1,2\n3,4\n5,6\n"_ba));

  QTRY_COMPARE(fixture.model().rowCount(), 3);
  QCOMPARE(fixture.session().selection()->currentIndex(),
           fixture.model().index(1, 1));
}

void tst_CsvSession::syncDuringAnEditShowsAfterEscape() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.openCell(0, 0);
  session.setTyped(u"x"_s);
  QVERIFY(fixture.syncWrites(u"table.csv"_s, "a,b\n1,9\n"_ba));
  QVERIFY(fixture.settle());

  session.dropCell();

  QTRY_COMPARE(fixture.model().index(0, 1).data().toString(), u"9"_s);
  QVERIFY(fixture.model().setData(fixture.model().index(0, 0), u"z"_s));
  session.save();
  QVERIFY(fixture.settle());
  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "a,b\nz,9\n"_ba);
  QVERIFY(conflictCopiesIn(data, *repository).isEmpty());
}

void tst_CsvSession::refusedValueStaysInItsCell() {
  const AppData data;
  QVERIFY(data.isValid());
  // C12: the style none, with the separator `,`.
  const auto repository = withFile(data, u"table.csv"_s, "x,y\n\"abc,1\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  QSignalSpy notified(&session, &CsvSession::notified);
  session.openCell(0, 1);
  session.setTyped(u"a,b"_s);

  QVERIFY(!session.commitCell());

  QVERIFY(session.isCellOpen());
  QCOMPARE(session.typed(), u"a,b"_s);
  QVERIFY(!session.cellError().isEmpty());
  QCOMPARE(fixture.model().index(0, 1).data().toString(), u"1"_s);

  session.openCell(0, 0);

  QCOMPARE(fixture.model().index(0, 1).data().toString(), u"1"_s);
  QCOMPARE(notified.count(), 1);
}

void tst_CsvSession::headerOnRenamesTheColumn() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "Name,Qty\napple,3\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();

  session.openCell(-1, 1);
  session.setTyped(u"Count"_s);
  QVERIFY(session.commitCell());
  session.save();
  QVERIFY(fixture.settle());

  QCOMPARE(fixture.model().headerData(1, Qt::Horizontal).toString(),
           u"Count"_s);
  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "Name,Count\napple,3\n"_ba);
}

void tst_CsvSession::fileOver50MiBSaysSo() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository =
      withFile(data, u"large.csv"_s, QByteArray(CsvSession::maxBytes + 1, 'x'));
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);

  QVERIFY(fixture.open(u"large.csv"_s));

  QVERIFY(fixture.session().isTooLarge());
  QVERIFY(fixture.session().isReadOnly());
  QVERIFY(fixture.model().index(0, 0).data().toString().isEmpty());
}

void tst_CsvSession::tableIsReadOnlyWhileTheNextFileReads() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"a.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"b.csv"_s, "c,d\n3,4\n"));
  Fixture fixture(data);
  QVERIFY(fixture.open(u"a.csv"_s));
  CsvSession &session = fixture.session();

  QSignalSpy changed(&fixture.workspace(), &Workspace::documentChanged);
  fixture.workspace().setDocumentPath(u"b.csv"_s);
  QVERIFY(changed.wait());

  QCOMPARE(session.path(), u"a.csv"_s);
  QVERIFY(session.isReadOnly());
  session.openCell(0, 0);
  QVERIFY(!session.isCellOpen());
  QTRY_COMPARE(session.path(), u"b.csv"_s);
  QVERIFY(!session.isReadOnly());
  QCOMPARE(contentOf(data.filePath(*repository, u"a.csv"_s)), "a,b\n1,2\n"_ba);
}

void tst_CsvSession::changeOfSeparatorKeepsTheEdit() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.openCell(0, 0);
  session.setTyped(u"x"_s);

  session.setSeparator(static_cast<int>(CsvSeparator::Semicolon));

  QTRY_VERIFY(!session.isChangingFormat());
  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "a,b\nx,2\n"_ba);
  QCOMPARE(fixture.model().columnCount(), 1);
  QCOMPARE(fixture.model().index(0, 0).data().toString(), u"x,2"_s);
  QVERIFY(!session.canUndo());
}

void tst_CsvSession::changeOfFormatWritesNothing() {
  const QByteArray bytes = "a,b\n1,2\n"_ba;
  const QDateTime modified(QDate(2025, 1, 2), QTime(3, 4));
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"table.csv"_s, bytes, modified));
  const QString file = data.filePath(*repository, u"table.csv"_s);
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();

  session.setSeparator(static_cast<int>(CsvSeparator::Semicolon));
  QTRY_VERIFY(!session.isChangingFormat());
  QCOMPARE(session.separator(), static_cast<int>(CsvSeparator::Semicolon));
  session.save();
  fixture.workspace().setDocumentPath({});
  QVERIFY(fixture.settle());

  QCOMPARE(contentOf(file), bytes);
  QCOMPARE(QFileInfo(file).lastModified(), modified);
}

void tst_CsvSession::fileWithAnErrorIsReadOnly() {
  // C13: the file of C12, then the style "" and no header.
  const QByteArray bytes = "x,y\n\"abc,1\n"_ba;
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, bytes);
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  CsvTableModel &model = fixture.model();
  session.setQuotes(static_cast<int>(CsvQuotes::Doubled));
  session.setHeader(false);
  QTRY_VERIFY(!session.isChangingFormat());
  QVERIFY(session.isReadOnly());
  QVERIFY(!session.error().isEmpty());
  QCOMPARE(model.rowCount(), 1);
  QCOMPARE(model.index(0, 1).data().toString(), u"y"_s);
  const QModelIndex cell = model.index(0, 0);
  const CsvSelection row{.kind = CsvSelection::Kind::Rows, .items = {0}};
  const CsvSelection column{.kind = CsvSelection::Kind::Columns, .items = {0}};

  session.openCell(0, 0);
  session.setTyped(u"z"_s);
  session.commitCell();
  model.setData(cell, u"z"_s);
  model.addRowAbove(row, cell);
  model.addRowBelow(row, cell);
  model.deleteRows(row, cell);
  model.moveRowsUp(row, cell);
  model.moveRowsDown(row, cell);
  model.addColumnLeft(column, cell);
  model.addColumnRight(column, cell);
  model.deleteColumns(column, cell);
  model.moveColumnsLeft(column, cell);
  model.moveColumnsRight(column, cell);
  model.clear(row, cell);
  model.paste(u"p\tq\nr"_s, {}, cell);
  model.undo();
  model.redo();
  session.save();
  fixture.workspace().setDocumentPath({});
  QVERIFY(fixture.settle());

  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)), bytes);
}

void tst_CsvSession::keptFormatOpensAgain() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.setHeader(false);
  QTRY_VERIFY(!session.isChangingFormat());
  QVERIFY(!session.hasHeader());

  fixture.workspace().setDocumentPath({});
  QVERIFY(fixture.open(u"table.csv"_s));

  QVERIFY(!session.hasHeader());
  QCOMPARE(fixture.model().rowCount(), 2);
}

void tst_CsvSession::keptFormatGoesWithARename() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();

  // With no edit, the read in the new format is on the worker before the
  // rename.
  session.setHeader(false);
  QVERIFY(session.isChangingFormat());
  fixture.workspace().rename({.path = u"table.csv"_s, .newName = u"renamed"_s});
  QTRY_COMPARE(session.path(), u"renamed.csv"_s);
  QTRY_VERIFY(!session.isChangingFormat());
  fixture.workspace().setDocumentPath({});
  QVERIFY(fixture.open(u"renamed.csv"_s));

  QVERIFY(!session.hasHeader());
}

void tst_CsvSession::keptFormatWithAnErrorIsDropped() {
  const QByteArray semicolons = "a;b\n1;2\n"_ba;
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, semicolons);
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.setHeader(false);
  QTRY_VERIFY(!session.isChangingFormat());
  QVERIFY(!session.hasHeader());
  fixture.workspace().setDocumentPath({});
  // With the separator ; the quote of "a,1" does not close its field.
  QVERIFY(data.put(*repository, u"table.csv"_s, "\"a,1\",b\n\"c,2\",d\n"));

  QVERIFY(fixture.open(u"table.csv"_s));

  QVERIFY(session.error().isEmpty());
  QCOMPARE(session.separator(), static_cast<int>(CsvSeparator::Comma));
  fixture.workspace().setDocumentPath({});
  QVERIFY(data.put(*repository, u"table.csv"_s, semicolons));
  QVERIFY(fixture.open(u"table.csv"_s));
  QVERIFY(session.hasHeader());
}

void tst_CsvSession::failedSaveKeepsTheFormat() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  QVERIFY(fixture.model().setData(fixture.model().index(0, 0), u"x"_s));
  const QSignalSpy failed(&session, &CsvSession::failed);

  {
    const PermissionChange locked(
        QFileInfo(data.filePath(*repository, u"table.csv"_s)).absolutePath(),
        QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    QVERIFY(locked.isSet());
    session.setSeparator(static_cast<int>(CsvSeparator::Semicolon));
    QTRY_VERIFY(!session.isChangingFormat());
  }

  QCOMPARE(failed.count(), 1);
  QCOMPARE(session.separator(), static_cast<int>(CsvSeparator::Comma));
  QCOMPARE(fixture.model().index(0, 0).data().toString(), u"x"_s);
}

void tst_CsvSession::movedColumnIsInTheFile() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.selectLine(Qt::Horizontal, 0, Qt::NoModifier);

  session.moveColumnsRight();
  session.save();
  QVERIFY(fixture.settle());

  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "b,a\n2,1\n"_ba);
  QVERIFY(session.selection()->isColumnSelected(1));
}

void tst_CsvSession::commandTakesTheOpenCell() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n3,4\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.openCell(0, 0);
  session.setTyped(u"x"_s);

  session.deleteRows();
  session.save();
  QVERIFY(fixture.settle());

  QVERIFY(!session.isCellOpen());
  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "a,b\n3,4\n"_ba);
  session.undo();
  QCOMPARE(fixture.model().index(0, 0).data().toString(), u"x"_s);
}

void tst_CsvSession::copyGivesTabsAndRows() {
  const AppData data;
  QVERIFY(data.isValid());
  // C29
  const auto repository =
      withFile(data, u"table.csv"_s, "a,b\n\"p\tq\",r\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.selectLine(Qt::Vertical, 0, Qt::NoModifier);
  session.selectLine(Qt::Vertical, 1, Qt::ShiftModifier);

  session.copy();

  QCOMPARE(QGuiApplication::clipboard()->text(), u"p q\tr\n1\t2"_s);
}

void tst_CsvSession::refusedTextStopsTheCommand() {
  const AppData data;
  QVERIFY(data.isValid());
  // C12: the style none, with the separator `,`.
  const auto repository = withFile(data, u"table.csv"_s, "x,y\n\"abc,1\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.openCell(0, 1);
  session.setTyped(u"a,b"_s);

  session.addRowBelow();

  QCOMPARE(fixture.model().rowCount(), 1);
  QVERIFY(session.isCellOpen());
  QCOMPARE(session.typed(), u"a,b"_s);
  QVERIFY(!session.cellError().isEmpty());
}

void tst_CsvSession::pasteOfOneValueReplacesTheCell() {
  const AppData data;
  QVERIFY(data.isValid());
  // A new table: one row, so a cell is a whole column too.
  const auto repository = withFile(data, u"table.csv"_s, ",,\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.setCurrent(0, 1);
  QGuiApplication::clipboard()->setText(u"word"_s);

  session.paste();

  QCOMPARE(fixture.model().rowCount(), 1);
  QCOMPARE(fixture.model().index(0, 1).data().toString(), u"word"_s);
}

void tst_CsvSession::addedRowIsSelectedInTheGrid() {
  const AppData data;
  QVERIFY(data.isValid());
  // C26
  const auto repository =
      withFile(data, u"table.csv"_s, "a,b\n1,1\n2,2\n3,3\n4,4\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.selectLine(Qt::Vertical, 1, Qt::NoModifier);
  session.selectLine(Qt::Vertical, 2, Qt::ShiftModifier);

  session.addRowBelow();

  QCOMPARE(fixture.model().rowCount(), 5);
  QCOMPARE(fixture.model().index(3, 0).data().toString(), QString());
  const QModelIndexList selected = session.selection()->selectedRows();
  QCOMPARE(selected.size(), 1);
  QCOMPARE(selected.first().row(), 3);
}

void tst_CsvSession::deletedRowsComeBackSelected() {
  const AppData data;
  QVERIFY(data.isValid());
  // C31: rows 3 and 5 of the grid.
  const auto repository =
      withFile(data, u"table.csv"_s, "a,b\n1,1\n2,2\n3,3\n4,4\n5,5\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.selectLine(Qt::Vertical, 2, Qt::NoModifier);
  session.selectLine(Qt::Vertical, 4, Qt::ControlModifier);
  session.deleteRows();
  QCOMPARE(fixture.model().rowCount(), 3);

  session.undo();

  QCOMPARE(fixture.model().index(2, 0).data().toString(), u"3"_s);
  QCOMPARE(fixture.model().index(4, 0).data().toString(), u"5"_s);
  const QModelIndexList selected = session.selection()->selectedRows();
  QList<int> rows;
  rows.reserve(selected.size());
  for (const QModelIndex &row : selected) {
    rows.append(row.row());
  }
  std::ranges::sort(rows);
  QCOMPARE(rows, (QList<int>{2, 4}));
}

void tst_CsvSession::convertLeavesTheFileAlone() {
  const AppData data;
  QVERIFY(data.isValid());
  // C33
  const auto repository = withFile(data, u"table.csv"_s, "x,y\n1,2.50\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  QSignalSpy converted(&session, &CsvSession::converted);
  QCOMPARE(session.convertedName(), u"table-converted.csv"_s);

  session.convert({{u"encoding"_s, static_cast<int>(CsvEncoding::Utf8)},
                   {u"separator"_s, static_cast<int>(CsvSeparator::Semicolon)},
                   {u"quotes"_s, static_cast<int>(CsvQuotes::Doubled)},
                   {u"decimal"_s, static_cast<int>(CsvDecimal::Comma)},
                   {u"header"_s, true}},
                  session.convertedName());

  QVERIFY(converted.wait());
  QCOMPARE(converted.constFirst().constFirst().toString(),
           u"table-converted.csv"_s);
  QCOMPARE(contentOf(data.filePath(*repository, u"table-converted.csv"_s)),
           "x;y\n1;2,50\n"_ba);
  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "x,y\n1,2.50\n"_ba);
}

void tst_CsvSession::convertNamesTheCellThatDoesNotFit() {
  const AppData data;
  QVERIFY(data.isValid());
  // C23
  const auto repository =
      withFile(data, u"table.csv"_s, "x,y\n1,2\n3,\xe4\xb8\xad\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  QSignalSpy failed(&session, &CsvSession::convertFailed);

  session.convert({{u"encoding"_s, static_cast<int>(CsvEncoding::Windows1252)},
                   {u"separator"_s, static_cast<int>(CsvSeparator::Comma)},
                   {u"quotes"_s, static_cast<int>(CsvQuotes::Doubled)},
                   {u"decimal"_s, static_cast<int>(CsvDecimal::Point)},
                   {u"header"_s, true}},
                  session.convertedName());

  QTRY_COMPARE(failed.size(), 1);
  const QString message = failed.constFirst().constFirst().toString();
  QVERIFY2(message.contains(u"B2"_s), qPrintable(message));
  QVERIFY(fixture.settle());
  QVERIFY(
      !QFileInfo::exists(data.filePath(*repository, u"table-converted.csv"_s)));
}

void tst_CsvSession::convertRefusesANameInUse() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "x,y\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"other.csv"_s, "keep\n"));
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  QSignalSpy failed(&session, &CsvSession::convertFailed);

  session.convert({{u"encoding"_s, static_cast<int>(CsvEncoding::Utf8)},
                   {u"separator"_s, static_cast<int>(CsvSeparator::Semicolon)},
                   {u"quotes"_s, static_cast<int>(CsvQuotes::Doubled)},
                   {u"decimal"_s, static_cast<int>(CsvDecimal::Point)},
                   {u"header"_s, true}},
                  u"other.csv"_s);

  QTRY_COMPARE(failed.size(), 1);
  QCOMPARE(contentOf(data.filePath(*repository, u"other.csv"_s)), "keep\n"_ba);
}

void tst_CsvSession::menuOfASelectedRowKeepsTheSelection() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository =
      withFile(data, u"table.csv"_s, "a,b\n1,1\n2,2\n3,3\n4,4\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.selectLine(Qt::Vertical, 0, Qt::NoModifier);
  session.selectLine(Qt::Vertical, 1, Qt::ShiftModifier);

  session.selectForMenu(1, -1);
  session.deleteRows();

  QCOMPARE(fixture.model().rowCount(), 2);
  QCOMPARE(fixture.model().index(0, 0).data().toString(), u"3"_s);
}

void tst_CsvSession::menuOfAColumnSelectsIt() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b,c\n1,2,3\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.setCurrent(0, 0);

  session.selectForMenu(-1, 2);
  session.deleteColumns();

  QCOMPARE(fixture.model().columnCount(), 2);
  QCOMPARE(fixture.model().index(0, 0).data().toString(), u"1"_s);
  QCOMPARE(fixture.model().index(0, 1).data().toString(), u"2"_s);
}

void tst_CsvSession::commandTakesTheRowThatShowsSelected() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository =
      withFile(data, u"table.csv"_s, "a,b\n1,1\n2,2\n3,3\n4,4\n5,5\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  // The header of row 3, then Enter, a text and Enter.
  session.selectLine(Qt::Vertical, 2, Qt::NoModifier);
  session.openCurrent();
  session.setTyped(u"x"_s);
  QVERIFY(session.commitCell());
  session.moveCurrent(1, 0);
  QList<int> shown;
  for (int row = 0; row < fixture.model().rowCount(); ++row) {
    if (session.selection()->isSelected(fixture.model().index(row, 0)) ||
        session.selection()->isSelected(fixture.model().index(row, 1))) {
      shown.append(row);
    }
  }

  session.deleteRows();

  QCOMPARE(shown, QList<int>{3});
  QCOMPARE(fixture.model().index(3, 0).data().toString(), u"5"_s);
}

void tst_CsvSession::waitingReadDoesNotHideTheNextFile() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"a.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"b.csv"_s, "x,y\n3,4\n"));
  Fixture fixture(data);
  QVERIFY(fixture.open(u"a.csv"_s));
  CsvSession &session = fixture.session();
  // A sync that changed nothing: the session reads a.csv again.
  QSignalSpy reloaded(&fixture.workspace(), &Workspace::documentChanged);
  fixture.workspace().afterSync(fixture.repository(), {u"a.csv"_s});
  QVERIFY(reloaded.wait());
  // The tap on b.csv, then an edit and its save before b.csv opens: the read
  // of a.csv comes back during the save, and the save settles after the open
  // of b.csv.
  fixture.workspace().setDocumentPath(u"b.csv"_s);
  QVERIFY(fixture.model().setData(fixture.model().index(0, 0), u"x"_s));
  session.save();

  QVERIFY(fixture.settle());
  QVERIFY(fixture.settle());

  QTRY_COMPARE(session.path(), u"b.csv"_s);
  QVERIFY(!session.isReadOnly());
  QCOMPARE(contentOf(data.filePath(*repository, u"a.csv"_s)), "a,b\nx,2\n"_ba);
}

void tst_CsvSession::commandsAfterSelectAllAreQuick() {
  constexpr int rowCount = 50'000;
  constexpr qint64 limit = 3000;
  QByteArray file = "a,b\n"_ba;
  file.reserve(qsizetype{rowCount} * 4);
  for (int row = 0; row < rowCount; ++row) {
    file += "1,2\n";
  }
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, file);
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  QElapsedTimer timer;
  timer.start();

  session.selectAll();
  session.copy();
  session.deleteRows();

  const qint64 elapsed = timer.elapsed();
  // The header stays.
  QCOMPARE(fixture.model().rowCount(), 0);
  QVERIFY2(elapsed < limit, qPrintable(u"%1 ms"_s.arg(elapsed)));
}

void tst_CsvSession::refusedTextAtASwitchSaysSo() {
  const AppData data;
  QVERIFY(data.isValid());
  // E8 is no UTF-8: the file is Windows-1252, which has no 中.
  const auto repository = withFile(data, u"a.csv"_s, "a,b\n\xe8,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"b.csv"_s, "x,y\n3,4\n"));
  Fixture fixture(data);
  QVERIFY(fixture.open(u"a.csv"_s));
  CsvSession &session = fixture.session();
  QSignalSpy notified(&session, &CsvSession::notified);
  session.openCell(0, 0);
  session.setTyped(u"中"_s);

  QVERIFY(fixture.open(u"b.csv"_s));

  QCOMPARE(notified.size(), 1);
  QVERIFY(!notified.constFirst().constFirst().toString().isEmpty());
  QVERIFY(fixture.settle());
  QCOMPARE(contentOf(data.filePath(*repository, u"a.csv"_s)),
           "a,b\n\xe8,2\n"_ba);
}

void tst_CsvSession::renameAfterARefusedTextDoesNothing() {
  const AppData data;
  QVERIFY(data.isValid());
  // C12: the style none, with the separator `,`.
  const auto repository = withFile(data, u"table.csv"_s, "x,y\n\"abc,1\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.openCell(0, 1);
  session.setTyped(u"a,b"_s);
  // The column of the open cell: its current cell stays.
  session.selectLine(Qt::Horizontal, 1, Qt::NoModifier);

  session.renameColumn();
  session.openCurrent();

  QVERIFY(session.isCellOpen());
  QCOMPARE(session.openRow(), 0);
  QCOMPARE(session.typed(), u"a,b"_s);
}

void tst_CsvSession::menuOfACellInSelectedRowsAddsAColumnThere() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository =
      withFile(data, u"table.csv"_s, "a,b,c\n1,2,3\n4,5,6\n7,8,9\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.setCurrent(0, 0);
  session.selectLine(Qt::Vertical, 0, Qt::NoModifier);
  session.selectLine(Qt::Vertical, 1, Qt::ShiftModifier);

  session.selectForMenu(1, 2);
  session.addColumnLeft();

  QCOMPARE(fixture.model().columnCount(), 4);
  QCOMPARE(fixture.model().index(0, 0).data().toString(), u"1"_s);
  QCOMPARE(fixture.model().index(0, 1).data().toString(), u"2"_s);
  QCOMPARE(fixture.model().index(0, 2).data().toString(), QString());
  QCOMPARE(fixture.model().index(0, 3).data().toString(), u"3"_s);
}

void tst_CsvSession::syncDuringAnEditShowsAfterTheSameText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  session.openCell(0, 0);
  session.setTyped(u"x"_s);
  QVERIFY(fixture.syncWrites(u"table.csv"_s, "a,b\n1,9\n"_ba));
  QVERIFY(fixture.settle());
  session.setTyped(u"1"_s);

  QVERIFY(session.commitCell());

  QTRY_COMPARE(fixture.model().index(0, 1).data().toString(), u"9"_s);
  QVERIFY(fixture.model().setData(fixture.model().index(0, 0), u"z"_s));
  session.save();
  QVERIFY(fixture.settle());
  QVERIFY(conflictCopiesIn(data, *repository).isEmpty());
}

void tst_CsvSession::syncDuringAnEditShowsAfterItsUndo() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = withFile(data, u"table.csv"_s, "a,b\n1,2\n");
  QVERIFY2(repository, errorOf(repository).constData());
  Fixture fixture(data);
  QVERIFY(fixture.open(u"table.csv"_s));
  CsvSession &session = fixture.session();
  QVERIFY(fixture.model().setData(fixture.model().index(0, 0), u"x"_s));
  QVERIFY(fixture.syncWrites(u"table.csv"_s, "a,b\n1,9\n"_ba));
  QVERIFY(fixture.settle());

  session.undo();

  QTRY_COMPARE(fixture.model().index(0, 1).data().toString(), u"9"_s);
  QVERIFY(fixture.model().setData(fixture.model().index(0, 0), u"z"_s));
  session.save();
  QVERIFY(fixture.settle());
  QVERIFY(conflictCopiesIn(data, *repository).isEmpty());
}

QTEST_MAIN(tst_CsvSession)
#include "tst_csvsession.moc"
