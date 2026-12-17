#include "csvfilemerge.h"
#include "csvformat.h"
#include "csvtable.h"
#include "csvtesting.h"

#include <QByteArray>
#include <QChar>
#include <QList>
#include <QRandomGenerator>
#include <QString>
#include <QStringList>
#include <QTest>

#include <optional>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

// randomMergesLoseNoText
constexpr quint32 randomSeed = 20261217;
constexpr int randomPairs = 2000;
constexpr int maxRows = 9;
constexpr int maxColumns = 4;
constexpr int maxCommands = 3;
constexpr int commandKinds = 10;

std::optional<QByteArray> merged(const QByteArray &ancestor,
                                 const QByteArray &ours,
                                 const QByteArray &theirs) {
  return mergeCsvFiles({.ancestor = ancestor, .ours = ours, .theirs = theirs});
}

void addVersions() {
  QTest::addColumn<QByteArray>("ancestor");
  QTest::addColumn<QByteArray>("ours");
  QTest::addColumn<QByteArray>("theirs");
}

// The values of each record of a UTF-8 file with `,` and `""`, or an error
// text when the file does not read.
QStringList valuesIn(const QByteArray &bytes) {
  const CsvReading reading = readCsv(QString::fromUtf8(bytes),
                                     CsvSeparator::Comma, CsvQuotes::Doubled);
  if (reading.error) {
    return {u"the file does not read"_s};
  }
  QStringList values;
  for (const QStringList &record : reading.cells) {
    values.append(record);
  }
  return values;
}

// A table of 1 to 9 records with values that repeat, so that equal records
// are common.
QByteArray randomTable(QRandomGenerator &random) {
  const QStringList values{u"x"_s, u"y"_s, QString()};
  const int rows = random.bounded(1, maxRows + 1);
  const int columns = random.bounded(1, maxColumns + 1);
  QStringList records;
  records.reserve(rows);
  QStringList fields;
  fields.reserve(columns);
  for (int row = 0; row < rows; ++row) {
    fields.clear();
    for (int column = 0; column < columns; ++column) {
      fields.append(values.at(random.bounded(static_cast<int>(values.size()))));
    }
    records.append(fields.join(u','));
  }
  QString text = records.join(u'\n');
  if (random.bounded(2) == 0) {
    text += u'\n';
  }
  return text.toUtf8();
}

// The edits of one device, through the commands of the table. Each new text
// is the prefix of the device and a number of its own.
class RandomEditor {
public:
  RandomEditor(QRandomGenerator *random, QChar prefix)
      : m_random(random), m_prefix(prefix) {}

  // `ancestor` after 1 to 3 commands.
  QByteArray edited(const QByteArray &ancestor) {
    CsvTable table(ancestor, CsvFormat{});
    const int commands = m_random->bounded(1, maxCommands + 1);
    for (int command = 0; command < commands; ++command) {
      edit(table);
    }
    return table.bytes().value_or(QByteArray());
  }

private:
  QString newText() { return m_prefix + QString::number(++m_count); }

  qsizetype below(qsizetype size) {
    return m_random->bounded(static_cast<int>(size));
  }

  void edit(CsvTable &table) {
    const qsizetype rows = table.recordCount();
    const qsizetype columns = table.columnCount();
    switch (m_random->bounded(commandKinds)) {
    case 0:
    case 1:
    case 2:
      std::ignore = table.setValue(
          {.record = below(rows), .column = below(columns)}, newText());
      break;
    case 3:
    case 4:
      std::ignore = table.paste(below(rows + 1), {{newText(), newText()}});
      break;
    case 5:
      std::ignore = table.removeRows({.first = below(rows), .count = 1});
      break;
    case 6:
    case 7:
      std::ignore =
          table.moveRows({.first = below(rows), .count = 1}, below(rows));
      break;
    case 8:
      std::ignore =
          below(2) == 0
              ? table.insertColumns({.first = below(columns + 1), .count = 1})
              : table.removeColumns({.first = below(columns), .count = 1});
      break;
    default:
      std::ignore = table.moveColumns({.first = below(columns), .count = 1},
                                      below(columns));
      break;
    }
  }

  QRandomGenerator *m_random;
  QChar m_prefix;
  int m_count = 0;
};

QStringList newTexts(const QByteArray &bytes, QChar prefix) {
  QStringList texts = valuesIn(bytes);
  texts.removeIf(
      [prefix](const QString &value) { return !value.startsWith(prefix); });
  return texts;
}

QByteArray described(int pair, const QList<QByteArray> &files) {
  QByteArray text = "pair " + QByteArray::number(pair);
  for (const QByteArray &file : files) {
    text += " | " + QByteArray(file).replace('\n', "\\n");
  }
  return text;
}

} // namespace

class tst_CsvFileMerge : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void mergesBothChanges_data();
  void mergesBothChanges();
  void sameRowAddedOnBothSidesStaysOnce_data();
  void sameRowAddedOnBothSidesStaysOnce();
  void unclearMergeKeepsBothFiles_data();
  void unclearMergeKeepsBothFiles();
  void randomMergesLoseNoText();
  void recordWithALineBreakStaysWhole();
  void mergeWithItselfChangesNothing_data();
  void mergeWithItselfChangesNothing();
};

void tst_CsvFileMerge::mergesBothChanges_data() {
  addVersions();
  QTest::addColumn<QByteArray>("expected");

  QTest::newRow("C35: neighbor rows")
      << "name,qty\napple,1\npear,2\nplum,3\n"_ba
      << "name,qty\napple,1\npear,20\nplum,3\n"_ba
      << "name,qty\napple,1\npear,2\nplum,30\n"_ba
      << "name,qty\napple,1\npear,20\nplum,30\n"_ba;
  QTest::newRow("C36: two cells of one row")
      << "name,qty,unit\napple,1,kg\npear,2,kg\n"_ba
      << "name,qty,unit\napple,1,kg\npear,5,kg\n"_ba
      << "name,qty,unit\napple,1,kg\npear,2,lb\n"_ba
      << "name,qty,unit\napple,1,kg\npear,5,lb\n"_ba;
  QTest::newRow("C37: a row at the end on each side")
      << "name,qty\napple,1\n"_ba << "name,qty\napple,1\npear,2\n"_ba
      << "name,qty\napple,1\nplum,3\n"_ba
      << "name,qty\napple,1\npear,2\nplum,3\n"_ba;
  QTest::newRow("C42: a row changed, the next one deleted")
      << "n,v\na,1\nb,2\nc,3\n"_ba << "n,v\na,9\nb,2\nc,3\n"_ba
      << "n,v\na,1\nc,3\n"_ba << "n,v\na,9\nc,3\n"_ba;
  QTest::newRow("C45: the last record changed, a row after it")
      << "n,v\na,1"_ba << "n,v\na,2"_ba << "n,v\na,1\nb,3\n"_ba
      << "n,v\na,2\nb,3"_ba;
  QTest::newRow("rows changed one for one on both sides")
      << "n,a,b\nr1,1,1\nr2,2,2\nr3,3,3\n"_ba
      << "n,a,b\nr1,5,1\nr2,2,2\nr3,6,3\n"_ba
      << "n,a,b\nr1,1,7\nr2,2,8\nr3,3,9\n"_ba
      << "n,a,b\nr1,5,7\nr2,2,8\nr3,6,9\n"_ba;
}

void tst_CsvFileMerge::mergesBothChanges() {
  QFETCH(QByteArray, ancestor);
  QFETCH(QByteArray, ours);
  QFETCH(QByteArray, theirs);
  QFETCH(QByteArray, expected);

  const std::optional<QByteArray> result = merged(ancestor, ours, theirs);

  QVERIFY(result.has_value());
  QCOMPARE(*result, expected);
}

void tst_CsvFileMerge::sameRowAddedOnBothSidesStaysOnce_data() {
  addVersions();
  QTest::addColumn<QByteArray>("expected");

  QTest::newRow("the same rows after a change before them")
      << "n,v\nx,0\ny,0\n"_ba << "n,v\nx,5\ny,0\na,1\nb,2\n"_ba
      << "n,v\nx,0\ny,0\na,1\nb,2\n"_ba << "n,v\nx,5\ny,0\na,1\nb,2\n"_ba;
  QTest::newRow("two remote ones and one local one give two")
      << "n,v\nx,0\n"_ba << "n,v\nx,0\na,1\nc,3\n"_ba
      << "n,v\nx,0\na,1\na,1\n"_ba << "n,v\nx,0\na,1\nc,3\na,1\n"_ba;
}

void tst_CsvFileMerge::sameRowAddedOnBothSidesStaysOnce() {
  QFETCH(QByteArray, ancestor);
  QFETCH(QByteArray, ours);
  QFETCH(QByteArray, theirs);
  QFETCH(QByteArray, expected);

  const std::optional<QByteArray> result = merged(ancestor, ours, theirs);

  QVERIFY(result.has_value());
  QCOMPARE(*result, expected);
}

void tst_CsvFileMerge::unclearMergeKeepsBothFiles_data() {
  addVersions();

  QTest::newRow("C38: a cell changed, a column deleted")
      << "a,b,c\n1,2,3\n4,5,6\n"_ba << "a,b,c\n1,9,3\n4,5,6\n"_ba
      << "a,c\n1,3\n4,6\n"_ba;
  QTest::newRow("C41: one cell in two ways")
      << "a,b\n1,2\n"_ba << "a,b\n1,5\n"_ba << "a,b\n1,7\n"_ba;
  QTest::newRow("C43: a row changed and deleted")
      << "a,b\n1,2\n3,4\n"_ba << "a,b\n1,9\n3,4\n"_ba << "a,b\n3,4\n"_ba;
  QTest::newRow("C44: a row moved, another one changed")
      << "a,b\n1,1\n2,2\n3,3\n4,4\n"_ba << "a,b\n2,2\n3,3\n4,4\n1,1\n"_ba
      << "a,b\n1,1\n2,2\n3,9\n4,4\n"_ba;
  QTest::newRow("a row deleted and one added, each row changed")
      << "name,qty\napple,1\npear,1\nplum,3\n"_ba
      << "name,qty\npear,1\nfig,1\nplum,3\n"_ba
      << "name,qty\napple,9\npear,8\nplum,7\n"_ba;
  QTest::newRow("a changed separator")
      << "a,b\n1,2\n3,4\n"_ba << "a;b\n1;2\n3;4\n"_ba << "a,b\n1,2\n3,9\n"_ba;
}

void tst_CsvFileMerge::unclearMergeKeepsBothFiles() {
  QFETCH(QByteArray, ancestor);
  QFETCH(QByteArray, ours);
  QFETCH(QByteArray, theirs);

  const std::optional<QByteArray> result = merged(ancestor, ours, theirs);

  QVERIFY2(!result.has_value(), result.value_or(QByteArray()).constData());
}

void tst_CsvFileMerge::randomMergesLoseNoText() {
  QRandomGenerator random(randomSeed);
  for (int pair = 0; pair < randomPairs; ++pair) {
    const QByteArray ancestor = randomTable(random);
    const QByteArray ours = RandomEditor(&random, u'o').edited(ancestor);
    const QByteArray theirs = RandomEditor(&random, u't').edited(ancestor);

    const std::optional<QByteArray> result = merged(ancestor, ours, theirs);

    if (!result) {
      continue;
    }
    const QStringList values = valuesIn(*result);
    const QStringList texts = newTexts(ours, u'o') + newTexts(theirs, u't');
    for (const QString &text : texts) {
      QVERIFY2(values.count(text) == 1,
               described(pair, {ancestor, ours, theirs, *result}).constData());
    }
  }
}

void tst_CsvFileMerge::recordWithALineBreakStaysWhole() {
  const QByteArray ancestor = "id,note,qty\n1,\"one\ntwo\",5\n2,x,6\n"_ba;
  const QByteArray ours = "id,note,qty\n1,\"one\ntwo\",7\n2,x,6\n"_ba;
  const QByteArray theirs = "id,note,qty\n9,\"one\ntwo\",5\n2,x,6\n"_ba;

  const std::optional<QByteArray> result = merged(ancestor, ours, theirs);

  QVERIFY(result.has_value());
  QCOMPARE(*result, "id,note,qty\n9,\"one\ntwo\",7\n2,x,6\n"_ba);
}

void tst_CsvFileMerge::mergeWithItselfChangesNothing_data() {
  QTest::addColumn<QByteArray>("bytes");

  QTest::newRow("C01") << "a,b,c\n1,2,3\n4,5,6"_ba;
  QTest::newRow("C02") << "Nome;Importo;Data\nRossi;12,50;2024-01-03\n"
                          "Bianchi;7,00;2024-02-11"_ba;
  QTest::newRow("C03") << "x\ty\n1.5\t2.5"_ba;
  QTest::newRow("C04") << "1,nome\n2,Anna\n3,Bruno"_ba;
  QTest::newRow("C05") << "name,age\nAnna,30,x\nBruno,41,y"_ba;
  QTest::newRow("C06") << "Citt\xE0,Prezzo\nPerch\xE8,\x80 5\n"_ba;
  QTest::newRow("C07") << "\xEF\xBB\xBFName,Age\nAnna,30\n"_ba;
  QTest::newRow("C08") << "\xFF\xFE"
                          "a\x00,\x00\xE8\x00\n\x00"_ba;
  QTest::newRow("C09") << "1\n2\n\n\n5\n6\n"_ba;
  QTest::newRow("C10") << R"("a""b",c)"_ba;
  QTest::newRow("C11") << R"("a\"b",c)"_ba;
  QTest::newRow("C12 and C13") << "x,y\n\"abc,1"_ba;
  QTest::newRow("C14") << R"(ab"c,d)"_ba;
  QTest::newRow("C15") << R"("a",b)"_ba;
  QTest::newRow("C16") << R"("a"b",c)"_ba;
  QTest::newRow("C17") << "a,b\r\nc,d\re,f\n"_ba;
  QTest::newRow("C18") << "a\xE2\x80\xA8"
                          "b"_ba;
  QTest::newRow("C40") << "a,b\n1,2,3\n4,5,6"_ba;
}

void tst_CsvFileMerge::mergeWithItselfChangesNothing() {
  QFETCH(QByteArray, bytes);
  const QByteArray ancestor = "id\n1\n"_ba;

  const std::optional<QByteArray> result = merged(ancestor, bytes, ancestor);

  QVERIFY(result.has_value());
  QCOMPARE(*result, bytes);
}

QTEST_GUILESS_MAIN(tst_CsvFileMerge)
#include "tst_csvfilemerge.moc"
