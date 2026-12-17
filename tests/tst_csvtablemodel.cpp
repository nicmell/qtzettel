#include "csvformat.h"
#include "csvtablemodel.h"

#include <QAbstractItemModelTester>
#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QMetaMethod>
#include <QMetaObject>
#include <QMetaProperty>
#include <QModelIndex>
#include <QPersistentModelIndex>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QVariant>

#include <algorithm>
#include <ranges>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

QStringList columnValues(const CsvTableModel &model, int column) {
  QStringList values;
  values.reserve(model.rowCount());
  for (int row = 0; row < model.rowCount(); ++row) {
    values.append(model.index(row, column).data().toString());
  }
  return values;
}

QStringList rowValues(const CsvTableModel &model, int row) {
  QStringList values;
  values.reserve(model.columnCount());
  for (int column = 0; column < model.columnCount(); ++column) {
    values.append(model.index(row, column).data().toString());
  }
  return values;
}

QStringList titles(const CsvTableModel &model) {
  QStringList values;
  values.reserve(model.columnCount());
  for (int column = 0; column < model.columnCount(); ++column) {
    values.append(model.headerData(column, Qt::Horizontal).toString());
  }
  return values;
}

CsvSelection rows(const QList<int> &items) {
  return {.kind = CsvSelection::Kind::Rows, .items = items};
}

CsvSelection columns(const QList<int> &items) {
  return {.kind = CsvSelection::Kind::Columns, .items = items};
}

enum class Move { RowDown, RowUp, ColumnRight, ColumnLeft };

// True if a dataChanged() of `spy` names `cell` and the role MissingRole.
bool signalsMissing(const QSignalSpy &spy, const QModelIndex &cell) {
  return std::ranges::any_of(spy, [&cell](const QList<QVariant> &arguments) {
    const auto topLeft = arguments.at(0).toModelIndex();
    const auto bottomRight = arguments.at(1).toModelIndex();
    const auto roles = arguments.at(2).value<QList<int>>();
    return topLeft.row() <= cell.row() && cell.row() <= bottomRight.row() &&
           topLeft.column() <= cell.column() &&
           cell.column() <= bottomRight.column() &&
           (roles.isEmpty() || roles.contains(CsvTableModel::MissingRole));
  });
}

// A command of the grid, with a random selection and current cell.
class RandomCommands {
public:
  explicit RandomCommands(CsvTableModel *model) : m_model(model) {}

  void runOne() {
    const CsvSelection selection = randomSelection();
    const QModelIndex current = randomCurrent();
    switch (m_random.bounded(16)) {
    case 0:
      m_model->addRowAbove(selection, current);
      break;
    case 1:
      m_model->addRowBelow(selection, current);
      break;
    case 2:
      m_model->deleteRows(selection, current);
      break;
    case 3:
      m_model->moveRowsUp(selection, current);
      break;
    case 4:
      m_model->moveRowsDown(selection, current);
      break;
    case 5:
      m_model->addColumnLeft(selection, current);
      break;
    case 6:
      m_model->addColumnRight(selection, current);
      break;
    case 7:
      m_model->deleteColumns(selection, current);
      break;
    case 8:
      m_model->moveColumnsLeft(selection, current);
      break;
    case 9:
      m_model->moveColumnsRight(selection, current);
      break;
    case 10:
      m_model->clear(selection, current);
      break;
    case 11:
      m_model->paste(pick(m_pastes), selection, current);
      break;
    case 12:
      m_model->setHeaderData(randomItem(m_model->columnCount()), Qt::Horizontal,
                             pick(m_values));
      break;
    default:
      m_model->setData(current, pick(m_values));
      break;
    }
  }

private:
  QString pick(const QStringList &list) {
    return list.at(static_cast<int>(m_random.bounded(list.size())));
  }

  int randomItem(int count) { return count == 0 ? 0 : m_random.bounded(count); }

  CsvSelection randomSelection() {
    const int kind = m_random.bounded(3);
    if (kind == 0) {
      return {};
    }
    const int count = kind == 1 ? m_model->rowCount() : m_model->columnCount();
    QList<int> items;
    for (int item = 0; item < count; ++item) {
      if (m_random.bounded(3) == 0) {
        items.append(item);
      }
    }
    if (items.isEmpty()) {
      return {};
    }
    return kind == 1 ? rows(items) : columns(items);
  }

  QModelIndex randomCurrent() {
    if (m_random.bounded(4) == 0) {
      return {};
    }
    return m_model->index(randomItem(m_model->rowCount()),
                          randomItem(m_model->columnCount()));
  }

  CsvTableModel *m_model;
  QRandomGenerator m_random{20261217};
  QStringList m_values{
      QString(), u"x"_s,          u"7"_s,        u"a,b"_s,
      u"q\"q"_s, u"two\nlines"_s, u" padded "_s,
  };
  QStringList m_pastes{
      u"p"_s,
      u"p\tq"_s,
      u"p\tq\tr\ts\tt\nu"_s,
      u"1\r\n2\r\n"_s,
  };
};

} // namespace

class tst_CsvTableModel : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void rowGoesUnderTheSelection();
  void columnGoesFirstWithNoSelection_data();
  void columnGoesFirstWithNoSelection();
  void copyPutsASpaceForATab();
  void pasteMakesItsColumns();
  void undoPutsDeletedRowsBack();
  void deleteSelectsTheColumnAtItsPlace_data();
  void deleteSelectsTheColumnAtItsPlace();
  void renamedColumnShowsItsTitle();
  void movedItemKeepsItsPersistentIndex_data();
  void movedItemKeepsItsPersistentIndex();
  void missingCellSignalsItsChange_data();
  void missingCellSignalsItsChange();
  void undoAfterEachCommandGivesTheFileBack();
  void historyKeepsTheLast100Steps();
  void largeCommandsDropTheOldestSteps();
  void movesOfManyRowsDropTheOldestSteps();
  void clearOfALongColumnIsQuick();
  void clearOfAColumnSignalsOnce();
  void undoFollowsTheHistory();
  void commandsWithNoCurrentCellWarnNothing();
};

void tst_CsvTableModel::rowGoesUnderTheSelection() {
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read("a\nb\nc\nd\n", CsvFormat());

  const CsvSelection selected = model.addRowBelow(rows({1, 2}), {});

  QCOMPARE(selected, rows({3}));
  QCOMPARE(columnValues(model, 0),
           (QStringList{u"a"_s, u"b"_s, u"c"_s, QString(), u"d"_s}));
}

void tst_CsvTableModel::columnGoesFirstWithNoSelection_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<QString>("firstValue");
  QTest::addColumn<QStringList>("letters");

  QTest::newRow("C27: 3 columns")
      << "x,y,z\n"_ba << u"x"_s << QStringList{u"A"_s, u"B"_s, u"C"_s, u"D"_s};
  QByteArray fields = "c1"_ba;
  for (int column = 2; column <= 29; ++column) {
    fields += ",c" + QByteArray::number(column);
  }
  QTest::newRow("C28: 30 columns")
      << fields + "\n"
      << u"c1"_s
      << QStringList{u"A"_s, u"B"_s, u"C"_s,  u"D"_s,  u"E"_s,  u"F"_s,
                     u"G"_s, u"H"_s, u"I"_s,  u"J"_s,  u"K"_s,  u"L"_s,
                     u"M"_s, u"N"_s, u"O"_s,  u"P"_s,  u"Q"_s,  u"R"_s,
                     u"S"_s, u"T"_s, u"U"_s,  u"V"_s,  u"W"_s,  u"X"_s,
                     u"Y"_s, u"Z"_s, u"AA"_s, u"AB"_s, u"AC"_s, u"AD"_s};
}

void tst_CsvTableModel::columnGoesFirstWithNoSelection() {
  QFETCH(QByteArray, bytes);
  QFETCH(QString, firstValue);
  QFETCH(QStringList, letters);
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read(bytes, CsvFormat());

  const CsvSelection selected = model.addColumnLeft({}, {});

  QCOMPARE(selected, columns({0}));
  QCOMPARE(titles(model), letters);
  QCOMPARE(model.index(0, 0).data().toString(), QString());
  QCOMPARE(model.index(0, 1).data().toString(), firstValue);
}

void tst_CsvTableModel::copyPutsASpaceForATab() {
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read("\"a\tb\",\"x\r\ny\",c\n", CsvFormat());

  QCOMPARE(model.copy(rows({0}), {}), u"a b\tx y\tc"_s);
}

void tst_CsvTableModel::pasteMakesItsColumns() {
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read("a,b\n", CsvFormat());
  QSignalSpy columnsInserted(&model, &CsvTableModel::columnsInserted);

  const CsvSelection selected = model.paste(u"p\tq\tr"_s, {}, {});

  QCOMPARE(selected, rows({1}));
  QCOMPARE(columnsInserted.count(), 1);
  QCOMPARE(rowValues(model, 1), (QStringList{u"p"_s, u"q"_s, u"r"_s}));
  QVERIFY(model.index(0, 2).data(CsvTableModel::MissingRole).toBool());
  QCOMPARE(model.table().bytes().value_or(QByteArray()), "a,b\np,q,r\n"_ba);
}

void tst_CsvTableModel::undoPutsDeletedRowsBack() {
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read("r1\nr2\nr3\nr4\nr5\nr6\n", CsvFormat());
  model.deleteRows(rows({2, 4}), {});
  QCOMPARE(columnValues(model, 0),
           (QStringList{u"r1"_s, u"r2"_s, u"r4"_s, u"r6"_s}));

  const CsvSelection selected = model.undo();

  QCOMPARE(selected, rows({2, 4}));
  QCOMPARE(columnValues(model, 0),
           (QStringList{u"r1"_s, u"r2"_s, u"r3"_s, u"r4"_s, u"r5"_s, u"r6"_s}));
  QVERIFY(!model.canUndo());
  QVERIFY(model.canRedo());
}

void tst_CsvTableModel::deleteSelectsTheColumnAtItsPlace_data() {
  QTest::addColumn<int>("deleted");
  QTest::addColumn<int>("selected");

  QTest::newRow("middle column") << 1 << 1;
  QTest::newRow("last column") << 2 << 1;
}

void tst_CsvTableModel::deleteSelectsTheColumnAtItsPlace() {
  QFETCH(int, deleted);
  QFETCH(int, selected);
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read("a,b,c\n", CsvFormat());

  QCOMPARE(model.deleteColumns(columns({deleted}), {}), columns({selected}));
}

void tst_CsvTableModel::renamedColumnShowsItsTitle() {
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read("Name,\napple,3\n", CsvFormat{.header = CsvHeader::On});
  QCOMPARE(model.headerData(1, Qt::Horizontal).toString(), u"B"_s);
  QSignalSpy headerChanged(&model, &CsvTableModel::headerDataChanged);

  QVERIFY(model.setHeaderData(1, Qt::Horizontal, u"Qty"_s));

  QCOMPARE(model.headerData(1, Qt::Horizontal).toString(), u"Qty"_s);
  QCOMPARE(headerChanged.count(), 1);
  QCOMPARE(model.table().bytes().value_or(QByteArray()),
           "Name,Qty\napple,3\n"_ba);
}

void tst_CsvTableModel::movedItemKeepsItsPersistentIndex_data() {
  QTest::addColumn<Move>("move");
  QTest::addColumn<int>("item");
  QTest::addColumn<int>("place");

  QTest::newRow("row down") << Move::RowDown << 0 << 1;
  QTest::newRow("row up") << Move::RowUp << 1 << 0;
  QTest::newRow("column right") << Move::ColumnRight << 0 << 1;
  QTest::newRow("column left") << Move::ColumnLeft << 1 << 0;
}

void tst_CsvTableModel::movedItemKeepsItsPersistentIndex() {
  QFETCH(Move, move);
  QFETCH(int, item);
  QFETCH(int, place);
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read("a,b,c\nd,e,f\ng,h,i\n", CsvFormat());
  const bool rowMove = move == Move::RowDown || move == Move::RowUp;
  const QPersistentModelIndex moved =
      rowMove ? model.index(item, 0) : model.index(0, item);
  const QString value = moved.data().toString();

  switch (move) {
  case Move::RowDown:
    model.moveRowsDown(rows({item}), {});
    break;
  case Move::RowUp:
    model.moveRowsUp(rows({item}), {});
    break;
  case Move::ColumnRight:
    model.moveColumnsRight(columns({item}), {});
    break;
  case Move::ColumnLeft:
    model.moveColumnsLeft(columns({item}), {});
    break;
  }

  QCOMPARE(rowMove ? moved.row() : moved.column(), place);
  QCOMPARE(moved.data().toString(), value);
}

void tst_CsvTableModel::missingCellSignalsItsChange_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<int>("column");
  QTest::addColumn<int>("changed");

  QTest::newRow("delete column 0 of a record of 1 field")
      << "a,b,c\nx\n"_ba << 0 << 0;
  QTest::newRow("move column 2 left in a record of 2 fields")
      << "a,b,c\nx,y\n"_ba << 2 << 1;
}

void tst_CsvTableModel::missingCellSignalsItsChange() {
  QFETCH(QByteArray, bytes);
  QFETCH(int, column);
  QFETCH(int, changed);
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read(bytes, CsvFormat());
  QSignalSpy dataChanged(&model, &CsvTableModel::dataChanged);

  if (column == changed) {
    model.deleteColumns(columns({column}), {});
  } else {
    model.moveColumnsLeft(columns({column}), {});
  }

  const QModelIndex cell = model.index(1, changed);
  QVERIFY(!cell.data(CsvTableModel::MissingRole).toBool());
  QVERIFY(signalsMissing(dataChanged, cell));
}

void tst_CsvTableModel::undoAfterEachCommandGivesTheFileBack() {
  const QByteArray file = "\"Name\",Qty,Note\r\n"
                          "apple,3,\"a, b\"\r\n"
                          "pear\r\n"
                          "plum,7,x,extra\r\n"
                          "fig,1,"_ba;
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read(file, CsvFormat{.header = CsvHeader::On});
  RandomCommands commands(&model);
  for (qsizetype command = 0; command < CsvTableModel::maxHistory; ++command) {
    commands.runOne();
  }
  const QByteArray edited = model.table().bytes().value_or(QByteArray());
  QVERIFY(model.canUndo());

  while (model.canUndo()) {
    model.undo();
  }
  QCOMPARE(model.table().bytes().value_or(QByteArray()), file);
  while (model.canRedo()) {
    model.redo();
  }
  QCOMPARE(model.table().bytes().value_or(QByteArray()), edited);
}

void tst_CsvTableModel::historyKeepsTheLast100Steps() {
  CsvTableModel model;
  model.read("a\n", CsvFormat());
  for (int edit = 0; edit < 1000; ++edit) {
    QVERIFY(model.setData(model.index(0, 0), QString::number(edit)));
  }

  int steps = 0;
  while (model.canUndo()) {
    model.undo();
    ++steps;
  }

  QCOMPARE(steps, 100);
  QCOMPARE(model.index(0, 0).data().toString(), u"899"_s);
}

void tst_CsvTableModel::largeCommandsDropTheOldestSteps() {
  // 80 records of 65,536 characters: each column command writes 10 MiB of
  // UTF-16 text, so 6 of them fit in the 64 MiB of the history.
  constexpr int records = 80;
  constexpr int commands = 10;
  QByteArray file;
  for (int record = 0; record < records; ++record) {
    file += QByteArray(65'536, 'x') + '\n';
  }
  CsvTableModel model;
  model.read(file, CsvFormat());
  QList<QByteArray> before;
  before.reserve(commands);
  for (int command = 0; command < commands; ++command) {
    before.append(model.table().bytes().value_or(QByteArray()));
    QCOMPARE(model.addColumnLeft({}, {}), columns({0}));
  }

  int step = commands;
  while (model.canUndo()) {
    model.undo();
    --step;
    QVERIFY2(model.table().bytes().value_or(QByteArray()) == before.at(step),
             qPrintable(u"undo of command %1"_s.arg(step)));
  }

  QCOMPARE(commands - step, 6);
}

void tst_CsvTableModel::movesOfManyRowsDropTheOldestSteps() {
  // Each move of 299,999 rows writes no text, and its inverse holds a record
  // for each of the 300,000 records of its span: far more than the text.
  constexpr int records = 300'000;
  constexpr int commands = 6;
  QByteArray file;
  QByteArray moved;
  for (int record = 0; record < records; ++record) {
    file += QByteArray::number(record) + '\n';
  }
  moved = QByteArray::number(records - 1) + '\n' +
          file.first(file.size() - QByteArray::number(records - 1).size() - 1);
  CsvTableModel model;
  model.read(file, CsvFormat());
  QList<int> top(records - 1);
  std::ranges::copy(std::views::iota(0, records - 1), top.begin());
  QList<int> bottom(records - 1);
  std::ranges::copy(std::views::iota(1, records), bottom.begin());

  for (int command = 0; command < commands; ++command) {
    if (command % 2 == 0) {
      QCOMPARE(model.moveRowsDown(rows(top), {}), rows(bottom));
    } else {
      QCOMPARE(model.moveRowsUp(rows(bottom), {}), rows(top));
    }
  }

  int undone = 0;
  while (model.canUndo()) {
    model.undo();
    ++undone;
  }
  const qsizetype entryBytes =
      qsizetype{records} * qsizetype{sizeof(CsvTableRecord)};
  QVERIFY2(undone >= 1 && undone < commands,
           qPrintable(QString::number(undone)));
  QVERIFY(undone == 1 ||
          qsizetype{undone} * entryBytes <= CsvTableModel::maxHistoryBytes);
  // Each undo that stayed gave back the bytes before its command.
  QCOMPARE(model.table().bytes().value_or(QByteArray()),
           (commands - undone) % 2 == 0 ? file : moved);
}

void tst_CsvTableModel::clearOfALongColumnIsQuick() {
  constexpr int rowCount = 50'000;
  constexpr qint64 limit = 3000;
  QByteArray file;
  for (int row = 0; row < rowCount; ++row) {
    file += "a,b,c\n";
  }
  CsvTableModel model;
  model.read(file, CsvFormat());
  QElapsedTimer timer;
  timer.start();

  model.clear(columns({1}), {});

  const qint64 elapsed = timer.elapsed();
  QCOMPARE(model.index(rowCount - 1, 1).data().toString(), QString());
  QVERIFY2(elapsed < limit, qPrintable(u"%1 ms"_s.arg(elapsed)));
}

void tst_CsvTableModel::clearOfAColumnSignalsOnce() {
  constexpr int rowCount = 1000;
  QByteArray file;
  for (int row = 0; row < rowCount; ++row) {
    file += "a,b,c\n";
  }
  CsvTableModel model;
  const QAbstractItemModelTester tester(
      &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  model.read(file, CsvFormat());
  QSignalSpy dataChanged(&model, &CsvTableModel::dataChanged);

  model.clear(columns({1}), {});

  QCOMPARE(dataChanged.count(), 1);
  QCOMPARE(dataChanged.first().at(0).toModelIndex(), model.index(0, 1));
  QCOMPARE(dataChanged.first().at(1).toModelIndex(),
           model.index(rowCount - 1, 1));
}

void tst_CsvTableModel::undoFollowsTheHistory() {
  CsvTableModel model;
  model.read("a,b\n", CsvFormat());
  const QMetaProperty canUndo = model.metaObject()->property(
      model.metaObject()->indexOfProperty("canUndo"));
  QVERIFY(canUndo.hasNotifySignal());
  QSignalSpy notified(&model, canUndo.notifySignal());

  QVERIFY(model.setData(model.index(0, 0), u"x"_s));

  QVERIFY(!notified.isEmpty());
  QVERIFY(canUndo.read(&model).toBool());
  notified.clear();

  model.read("a,b\n", CsvFormat{.separator = CsvSeparator::Semicolon});

  QVERIFY(!notified.isEmpty());
  QVERIFY(!canUndo.read(&model).toBool());
}

void tst_CsvTableModel::commandsWithNoCurrentCellWarnNothing() {
  CsvTableModel model;
  model.read("a,b\n1,2\n", CsvFormat());
  QTest::failOnWarning(QRegularExpression(u".*"_s));

  model.clear({}, {});
  std::ignore = model.copy({}, {});
  model.paste(u"p\tq"_s, {}, {});
  model.deleteRows({}, {});
  model.moveRowsDown({}, {});
  model.deleteColumns({}, {});
  model.moveColumnsRight({}, {});

  QCOMPARE(model.rowCount(), 3);
}

QTEST_GUILESS_MAIN(tst_CsvTableModel)
#include "tst_csvtablemodel.moc"
