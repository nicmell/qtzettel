#include "csvdetector.h"
#include "csvencoding.h"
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

#include <array>
#include <expected>
#include <optional>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

// randomMergesLoseNoText
constexpr quint32 randomSeed = 20261217;
// 2,000 pairs held no wrong merge of the count rule of rule 6 that the lead
// replaced on 2026-12-17, and 20,000 pairs hold 3.
constexpr int randomPairs = 20000;
constexpr int maxRows = 9;
constexpr int maxColumns = 4;
constexpr int maxCommands = 3;
constexpr int commandKinds = 11;
// The merge of 2026-12-17 merged 5,894 pairs of this seed.
constexpr int minimumMerges = 5000;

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
// are common. Half of the columns have one value in each record, as a unit
// or a category.
QByteArray randomTable(QRandomGenerator &random) {
  const QStringList values{u"x"_s, u"y"_s, QString()};
  const int count = static_cast<int>(values.size());
  const int rows = random.bounded(1, maxRows + 1);
  const int columns = random.bounded(1, maxColumns + 1);
  QList<int> constants;
  constants.reserve(columns);
  for (int column = 0; column < columns; ++column) {
    constants.append(random.bounded(2) == 0 ? random.bounded(count) : -1);
  }
  QStringList records;
  records.reserve(rows);
  QStringList fields;
  fields.reserve(columns);
  for (int row = 0; row < rows; ++row) {
    fields.clear();
    for (const int constant : std::as_const(constants)) {
      fields.append(
          values.at(constant >= 0 ? constant : random.bounded(count)));
    }
    records.append(fields.join(u','));
  }
  QString text = records.join(u'\n');
  if (random.bounded(2) == 0) {
    text += u'\n';
  }
  return text.toUtf8();
}

// A file after the edits of one device.
struct EditedFile {
  QByteArray bytes;
  // For each record, the record of the ancestor that it comes from, or -1
  // for a new one.
  QList<qsizetype> origins;
  // For each record of the ancestor: a command changed, removed or moved it.
  QList<bool> touched;
};

// The edits of one device, through the commands of the table. Each new text
// is the prefix of the device and a number of its own.
class RandomEditor {
public:
  RandomEditor(QRandomGenerator *random, QChar prefix)
      : m_random(random), m_prefix(prefix) {}

  // `ancestor` after 1 to 3 commands.
  EditedFile edited(const QByteArray &ancestor) {
    CsvTable table(ancestor, CsvFormat{});
    m_origins.clear();
    m_origins.reserve(table.recordCount());
    for (qsizetype record = 0; record < table.recordCount(); ++record) {
      m_origins.append(record);
    }
    m_touched = QList<bool>(table.recordCount(), false);
    const int commands = m_random->bounded(1, maxCommands + 1);
    for (int command = 0; command < commands; ++command) {
      edit(table);
    }
    return {.bytes = table.bytes().value_or(QByteArray()),
            .origins = m_origins,
            .touched = m_touched};
  }

private:
  QString newText() { return m_prefix + QString::number(++m_count); }

  qsizetype below(qsizetype size) {
    return size > 0 ? m_random->bounded(static_cast<int>(size)) : 0;
  }

  void touch(qsizetype record) {
    if (record < m_origins.size() && m_origins.at(record) >= 0) {
      m_touched[m_origins.at(record)] = true;
    }
  }

  void edit(CsvTable &table) {
    const qsizetype rows = table.recordCount();
    const qsizetype columns = table.columnCount();
    switch (m_random->bounded(commandKinds)) {
    case 0:
    case 1:
    case 2:
      editValue(table, {.record = below(rows), .column = below(columns)});
      break;
    case 3:
      editColumnValues(table, below(columns));
      break;
    case 4:
    case 5:
      addRow(table, below(rows + 1));
      break;
    case 6:
      removeRow(table, below(rows));
      break;
    case 7:
    case 8:
      moveRow(table, below(rows));
      break;
    default:
      editColumns(table);
      break;
    }
  }

  void editValue(CsvTable &table, CsvCell cell) {
    if (made(table, table.setValue(cell, newText()))) {
      touch(cell.record);
    }
  }

  // A new value in `column` of each record, so that a change spans rows.
  void editColumnValues(CsvTable &table, qsizetype column) {
    for (qsizetype record = 0; record < table.recordCount(); ++record) {
      editValue(table, {.record = record, .column = column});
    }
  }

  // A row with new texts, or a copy of a record, as a paste of a copied row.
  void addRow(CsvTable &table, qsizetype place) {
    QStringList values{newText(), newText()};
    if (table.recordCount() > 0 && below(2) == 0) {
      const qsizetype source = below(table.recordCount());
      values.clear();
      values.reserve(table.fieldCount(source));
      for (qsizetype column = 0; column < table.fieldCount(source); ++column) {
        values.append(table.value({.record = source, .column = column}));
      }
    }
    if (made(table, table.paste(place, {values}))) {
      m_origins.insert(place, -1);
    }
  }

  void removeRow(CsvTable &table, qsizetype record) {
    if (made(table, table.removeRows({.first = record, .count = 1}))) {
      touch(record);
      m_origins.remove(record);
    }
  }

  void moveRow(CsvTable &table, qsizetype record) {
    const qsizetype destination = below(table.recordCount());
    if (made(table,
             table.moveRows({.first = record, .count = 1}, destination))) {
      touch(record);
      m_origins.move(record, destination);
    }
  }

  void editColumns(CsvTable &table) {
    const qsizetype columns = table.columnCount();
    std::expected<CsvChange, CsvRefusal> change;
    switch (below(3)) {
    case 0:
      change = table.insertColumns({.first = below(columns + 1), .count = 1});
      break;
    case 1:
      change = table.removeColumns({.first = below(columns), .count = 1});
      break;
    default:
      change = table.moveColumns({.first = below(columns), .count = 1},
                                 below(columns));
      break;
    }
    if (made(table, change)) {
      m_touched.fill(true);
    }
  }

  QRandomGenerator *m_random;
  QChar m_prefix;
  int m_count = 0;
  QList<qsizetype> m_origins;
  QList<bool> m_touched;
};

// The records of a UTF-8 file with `,` and `""`, each one as its values.
QList<QStringList> recordsIn(const QByteArray &bytes) {
  return readCsv(QString::fromUtf8(bytes), CsvSeparator::Comma,
                 CsvQuotes::Doubled)
      .cells;
}

// One record of the ancestor and of each device.
struct RecordVersions {
  QStringList ancestor;
  QStringList ours;
  QStringList theirs;
};

// The record with the change of each device in each field. None if the
// devices gave a field two values, or if the records have other numbers of
// fields.
std::optional<QStringList> fieldMerge(const RecordVersions &versions) {
  const qsizetype count = versions.ancestor.size();
  if (versions.ours.size() != count || versions.theirs.size() != count) {
    return std::nullopt;
  }
  QStringList fields;
  fields.reserve(count);
  for (qsizetype field = 0; field < count; ++field) {
    const QString &before = versions.ancestor.at(field);
    const QString &mine = versions.ours.at(field);
    const QString &other = versions.theirs.at(field);
    if (mine != before && other != before && mine != other) {
      return std::nullopt;
    }
    fields.append(mine != before ? mine : other);
  }
  return fields;
}

// The records of one device, with EditedFile::origins and
// EditedFile::touched.
struct DeviceRecords {
  QList<QStringList> records;
  QList<qsizetype> origins;
  QList<bool> touched;
};

struct RandomPair {
  QList<QStringList> ancestor;
  DeviceRecords ours;
  DeviceRecords theirs;
};

// The records of `device` that can stand for record `index` of the ancestor:
// the one that comes from it, the new ones and the changed ones. Bytes do not
// tell a changed record from a new one at its place.
QList<QStringList> standIns(const RandomPair &pair, const DeviceRecords &device,
                            qsizetype index) {
  QList<QStringList> records;
  records.reserve(device.records.size());
  for (qsizetype record = 0; record < device.records.size(); ++record) {
    const qsizetype origin = device.origins.at(record);
    if (origin == index || origin < 0 ||
        device.records.at(record) != pair.ancestor.at(origin)) {
      records.append(device.records.at(record));
    }
  }
  return records;
}

bool isFieldMerge(const RandomPair &pair, const QStringList &record) {
  for (qsizetype index = 0; index < pair.ancestor.size(); ++index) {
    const QList<QStringList> ours = standIns(pair, pair.ours, index);
    const QList<QStringList> theirs = standIns(pair, pair.theirs, index);
    for (const QStringList &mine : ours) {
      for (const QStringList &other : theirs) {
        if (fieldMerge({.ancestor = pair.ancestor.at(index),
                        .ours = mine,
                        .theirs = other}) == record) {
          return true;
        }
      }
    }
  }
  return false;
}

// A record of `result` that is no record of the three versions and no field
// merge of one row.
std::optional<QStringList> strangeRecord(const RandomPair &pair,
                                         const QList<QStringList> &result) {
  for (const QStringList &record : result) {
    if (!pair.ancestor.contains(record) &&
        !pair.ours.records.contains(record) &&
        !pair.theirs.records.contains(record) && !isFieldMerge(pair, record)) {
      return record;
    }
  }
  return std::nullopt;
}

// A record of the ancestor that neither device touched and that `result`
// lacks. Equal records count together: bytes do not tell them apart.
std::optional<QStringList> lostRecord(const RandomPair &pair,
                                      const QList<QStringList> &result) {
  for (const QStringList &record : pair.ancestor) {
    qsizetype untouched = 0;
    for (qsizetype index = 0; index < pair.ancestor.size(); ++index) {
      if (pair.ancestor.at(index) == record) {
        untouched += 1 - static_cast<qsizetype>(pair.ours.touched.at(index)) -
                     static_cast<qsizetype>(pair.theirs.touched.at(index));
      }
    }
    if (result.count(record) < untouched) {
      return record;
    }
  }
  return std::nullopt;
}

DeviceRecords deviceRecords(const EditedFile &file) {
  return {.records = recordsIn(file.bytes),
          .origins = file.origins,
          .touched = file.touched};
}

// The values of `bytes` that start with `prefix`, once each time they are
// there.
QStringList newTexts(const QByteArray &bytes, QChar prefix) {
  QStringList texts = valuesIn(bytes);
  texts.removeIf(
      [prefix](const QString &value) { return !value.startsWith(prefix); });
  return texts;
}

// Two versions of `bytes` with the records of `bytes` and other line ends
// after the last one, in the encoding of `bytes`. None when it does not read.
QList<QByteArray> withOtherLastLineEnds(const QByteArray &bytes) {
  const CsvFormat format = detectCsvFormat(bytes);
  const CsvText decoded = decodeCsv(bytes, format.encoding);
  CsvReader reader(decoded.text, format.separator, format.quotes);
  std::optional<CsvRecord> last;
  while (std::optional<CsvRecord> record = reader.next()) {
    last = std::move(record);
  }
  if (!decoded.valid || reader.error() || !last) {
    return {};
  }
  const qsizetype end = last->start + last->length;
  const QStringView lineEnd =
      QStringView(decoded.text).sliced(end, last->lineEndLength);
  const std::array<QStringView, 3> lineEnds{u"\n", u"\r\n", u"\r"};
  QList<QByteArray> versions;
  versions.reserve(2);
  for (const QStringView other : lineEnds) {
    if (other != lineEnd && versions.size() < 2) {
      QString text = decoded.text.first(end);
      text += other;
      versions.append(encodeCsv(text, format.encoding, decoded.byteOrderMark)
                          .value_or(QByteArray()));
    }
  }
  return versions;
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
  void largeFilesAreNotMerged();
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

// The merge of two large versions held about 12 times the file in memory.
void tst_CsvFileMerge::largeFilesAreNotMerged() {
  const QByteArray line = "name,value,note\n";
  const QByteArray ancestor =
      line.repeated((largestMergedFile / line.size()) + 1);
  QVERIFY(ancestor.size() > largestMergedFile);
  const QByteArray ours = "first,value,note\n" + ancestor.sliced(line.size());
  const QByteArray theirs =
      ancestor.first(ancestor.size() - line.size()) + "last,value,note\n";

  const std::optional<QByteArray> result = merged(ancestor, ours, theirs);

  QVERIFY(!result.has_value());
}

void tst_CsvFileMerge::randomMergesLoseNoText() {
  QRandomGenerator random(randomSeed);
  int merges = 0;
  for (int pair = 0; pair < randomPairs; ++pair) {
    const QByteArray ancestor = randomTable(random);
    const EditedFile ours = RandomEditor(&random, u'o').edited(ancestor);
    const EditedFile theirs = RandomEditor(&random, u't').edited(ancestor);

    const std::optional<QByteArray> result =
        merged(ancestor, ours.bytes, theirs.bytes);

    if (!result) {
      continue;
    }
    ++merges;
    const QByteArray description =
        described(pair, {ancestor, ours.bytes, theirs.bytes, *result});
    const RandomPair records{.ancestor = recordsIn(ancestor),
                             .ours = deviceRecords(ours),
                             .theirs = deviceRecords(theirs)};
    QVERIFY2(records.ours.records.size() == ours.origins.size() &&
                 records.theirs.records.size() == theirs.origins.size(),
             description.constData());
    const QList<QStringList> mergedRecords = recordsIn(*result);
    QVERIFY2(!strangeRecord(records, mergedRecords), description.constData());
    QVERIFY2(!lostRecord(records, mergedRecords), description.constData());
    const QStringList values = valuesIn(*result);
    const QStringList texts =
        newTexts(ours.bytes, u'o') + newTexts(theirs.bytes, u't');
    for (const QString &text : texts) {
      QVERIFY2(values.count(text) == texts.count(text),
               description.constData());
    }
  }
  QVERIFY2(merges >= minimumMerges, QByteArray::number(merges).constData());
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
  const QList<QByteArray> others = withOtherLastLineEnds(bytes);
  QCOMPARE(others.size(), 2);

  const std::optional<QByteArray> result =
      merged(others.at(0), bytes, others.at(1));

  QVERIFY(result.has_value());
  QCOMPARE(*result, bytes);
}

QTEST_GUILESS_MAIN(tst_CsvFileMerge)
#include "tst_csvfilemerge.moc"
