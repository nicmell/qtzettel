#include "appconfiguration.h"
#include "appdata.h"
#include "csvdocumentformat.h"
#include "csvsession.h"
#include "csvtablemodel.h"
#include "formatregistry.h"
#include "markdownformat.h"
#include "repository.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFuture>
#include <QItemSelectionModel>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QTime>
#include <QUuid>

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
  session.setHeader(false);
  QTRY_VERIFY(!session.isChangingFormat());
  QVERIFY(!session.hasHeader());

  fixture.workspace().rename({.path = u"table.csv"_s, .newName = u"renamed"_s});
  QTRY_COMPARE(session.path(), u"renamed.csv"_s);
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

QTEST_MAIN(tst_CsvSession)
#include "tst_csvsession.moc"
