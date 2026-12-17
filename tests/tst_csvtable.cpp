#include "csvdetector.h"
#include "csvformat.h"
#include "csvtable.h"
#include "csvtesting.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QChar>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTest>

#include <expected>
#include <functional>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

using Command = std::function<std::expected<CsvChange, CsvRefusal>(CsvTable &)>;

QByteArray bytesOf(const CsvTable &table) {
  return table.bytes().value_or(QByteArray());
}

Command setting(CsvCell cell, const QString &value) {
  return [cell, value](CsvTable &table) {
    return made(table, table.setValue(cell, value));
  };
}

Command inserting(CsvRange rows) {
  return
      [rows](CsvTable &table) { return made(table, table.insertRows(rows)); };
}

Command pasting(qsizetype place, const QList<QStringList> &rows) {
  return [place, rows](CsvTable &table) {
    return made(table, table.paste(place, rows));
  };
}

Command removing(CsvRange rows) {
  return
      [rows](CsvTable &table) { return made(table, table.removeRows(rows)); };
}

Command moving(CsvRange rows, qsizetype destination) {
  return [rows, destination](CsvTable &table) {
    return made(table, table.moveRows(rows, destination));
  };
}

Command insertingColumns(CsvRange columns) {
  return [columns](CsvTable &table) {
    return made(table, table.insertColumns(columns));
  };
}

Command removingColumns(CsvRange columns) {
  return [columns](CsvTable &table) {
    return made(table, table.removeColumns(columns));
  };
}

Command movingColumns(CsvRange columns, qsizetype destination) {
  return [columns, destination](CsvTable &table) {
    return made(table, table.moveColumns(columns, destination));
  };
}

QByteArray eachByteBut(QByteArrayView missing) {
  QByteArray bytes;
  for (int code = 0; code <= 0xFF; ++code) {
    const char byte = static_cast<char>(code);
    if (!missing.contains(byte)) {
      bytes.append(byte);
    }
  }
  return bytes;
}

void addOpened(const char *name, const QByteArray &bytes) {
  QTest::newRow(name) << bytes << detectCsvFormat(bytes) << bytes;
}

void addRead(const char *name, const QByteArray &bytes,
             const CsvFormat &format) {
  QTest::newRow(name) << bytes << format << bytes;
}

void addRewritten(const char *name, const QByteArray &bytes,
                  const CsvFormat &format, const QByteArray &written) {
  QTest::newRow(name) << bytes << format << written;
}

// The files of step 40 that read with no error, and forms of a field that a
// writer can change. `written` is the file after each of its fields is
// written again.
void addFiles() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<CsvFormat>("format");
  QTest::addColumn<QByteArray>("written");

  const CsvFormat doubled;
  const CsvFormat backslash{.quotes = CsvQuotes::Backslash};
  const CsvFormat bare{.quotes = CsvQuotes::None};

  addOpened("C01: commas and a header", "a,b,c\n1,2,3\n4,5,6"_ba);
  addOpened("C02: semicolons and decimal commas",
            "Nome;Importo;Data\nRossi;12,50;2024-01-03\n"
            "Bianchi;7,00;2024-02-11"_ba);
  addOpened("C03: tabs", "x\ty\n1.5\t2.5"_ba);
  addOpened("C04: a number in the first record", "1,nome\n2,Anna\n3,Bruno"_ba);
  addOpened("C05: a shorter first record",
            "name,age\nAnna,30,x\nBruno,41,y"_ba);
  addOpened("C06: Windows-1252", "Citt\xE0,Prezzo\nPerch\xE8,\x80 5\n"_ba);
  addOpened("ISO-8859-1", "a\x81\xE8\n"_ba);
  addOpened("C07: UTF-8 with a byte order mark",
            "\xEF\xBB\xBFName,Age\nAnna,30\n"_ba);
  addOpened("C08: UTF-16 LE", "\xFF\xFE"
                              "a\x00,\x00\xE8\x00\n\x00"_ba);
  addOpened("UTF-16 BE", "\xFE\xFF\x00"
                         "a\x00,\x00\xE8\x00\n"_ba);
  addOpened("UTF-32 LE", "\xFF\xFE\x00\x00"
                         "a\x00\x00\x00"_ba);
  addOpened("UTF-32 BE", "\x00\x00\xFE\xFF\x00\x00\x00"
                         "a"_ba);
  addRead("UTF-16 LE with no byte order mark",
          "a\x00,\x00"
          "b\x00"_ba,
          CsvFormat{.encoding = CsvEncoding::Utf16Le});
  addOpened("an emoji in UTF-8", "\xF0\x9F\x98\x80,x\n"_ba);
  addRead("C09: empty lines", "1\n2\n\n\n5\n6\n"_ba, doubled);
  addRead("C10: two quotes for one", R"("a""b",c)"_ba, doubled);
  addRead("C11: backslash before a quote", R"("a\"b",c)"_ba, backslash);
  addOpened("C12: a quote that only the style none reads", "x,y\n\"abc,1"_ba);
  addRead("C15: quotes with no style", R"("a",b)"_ba, bare);
  addRead("C17: CR LF, CR and LF", "a,b\r\nc,d\re,f\n"_ba, doubled);
  addRead("C18: U+2028",
          "a\xE2\x80\xA8"
          "b"_ba,
          doubled);
  addOpened("C40: longer records after the first", "a,b\n1,2,3\n4,5,6"_ba);
  addRead("mixed line ends", "a,b\r\nc,d\ne,f\rg,h"_ba, doubled);
  addOpened("C21: quotes around each field", "\"1\",\"a b\",\"3\"\n"_ba);
  addRewritten("spaces at the ends of fields with no quotes", " a , b \n"_ba,
               doubled, "\" a \",\" b \"\n"_ba);
  addRewritten("a backslash before a letter", "\"a\\b\",c\n"_ba, backslash,
               "\"ab\",c\n"_ba);
  addRead("each byte that Windows-1252 has",
          eachByteBut("\x81\x8D\x8F\x90\x9D"),
          CsvFormat{.encoding = CsvEncoding::Windows1252,
                    .quotes = CsvQuotes::None});
  addRead(
      "each byte of ISO-8859-1", eachByteBut({}),
      CsvFormat{.encoding = CsvEncoding::Latin1, .quotes = CsvQuotes::None});
}

void compareAfterCommand() {
  QFETCH(QByteArray, bytes);
  QFETCH(Command, command);
  QFETCH(QByteArray, expected);
  CsvTable table(bytes, CsvFormat{});

  QVERIFY(command(table).has_value());

  QCOMPARE(bytesOf(table), expected);
  QCOMPARE(CsvTable(expected, CsvFormat{}).recordCount(), table.recordCount());
}

void addCommandColumns() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<Command>("command");
  QTest::addColumn<QByteArray>("expected");
}

} // namespace

class tst_CsvTable : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void fileWithNoEditKeepsItsBytes_data();
  void fileWithNoEditKeepsItsBytes();
  void cellSetToItsOwnValueKeepsTheBytes_data();
  void cellSetToItsOwnValueKeepsTheBytes();
  void fileReadWithALossIsReadOnly_data();
  void fileReadWithALossIsReadOnly();
  void editChangesOneRecord_data();
  void editChangesOneRecord();
  void newRecordTakesTheLineEndOfItsPlace_data();
  void newRecordTakesTheLineEndOfItsPlace();
  void columnCommandLeavesShortRecords_data();
  void columnCommandLeavesShortRecords();
  void lastRecordMovesUpWithALineEnd_data();
  void lastRecordMovesUpWithALineEnd();
  void valueThatDoesNotFitIsRefused_data();
  void valueThatDoesNotFitIsRefused();
  void refusedCommandChangesNothing_data();
  void refusedCommandChangesNothing();
  void quotedLineBreakStaysInItsCell_data();
  void quotedLineBreakStaysInItsCell();
  void undoGivesTheBytesBack_data();
  void undoGivesTheBytesBack();
  void convertWritesEachRecordFull_data();
  void convertWritesEachRecordFull();
  void convertChangesNoText();
  void convertNamesTheCellThatDoesNotFit_data();
  void convertNamesTheCellThatDoesNotFit();
  void commandPastTheLimitsIsRefused_data();
  void commandPastTheLimitsIsRefused();
};

void tst_CsvTable::fileWithNoEditKeepsItsBytes_data() { addFiles(); }

void tst_CsvTable::fileWithNoEditKeepsItsBytes() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvFormat, format);

  const CsvTable table(bytes, format);

  QVERIFY(table.isWritable());
  QCOMPARE(bytesOf(table), bytes);
}

void tst_CsvTable::cellSetToItsOwnValueKeepsTheBytes_data() { addFiles(); }

void tst_CsvTable::cellSetToItsOwnValueKeepsTheBytes() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvFormat, format);
  QFETCH(QByteArray, written);
  CsvTable table(bytes, format);

  for (qsizetype record = 0; record < table.recordCount(); ++record) {
    for (qsizetype column = 0; column < table.fieldCount(record); ++column) {
      const CsvCell cell{.record = record, .column = column};
      const QString value = table.value(cell);
      const QString other = value == u"x"_s ? u"y"_s : u"x"_s;
      QVERIFY(made(table, table.setValue(cell, other)).has_value());
      QVERIFY(made(table, table.setValue(cell, value)).has_value());
    }
  }

  QCOMPARE(bytesOf(table), written);
}

void tst_CsvTable::fileReadWithALossIsReadOnly_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<CsvFormat>("format");
  QTest::addColumn<qsizetype>("records");

  const CsvFormat utf16{.encoding = CsvEncoding::Utf16Le};
  QTest::newRow("odd number of bytes in UTF-16") << "\xFF\xFE"
                                                    "a\x00"
                                                    "b"_ba
                                                 << utf16 << qsizetype{1};
  QTest::newRow("half of a surrogate pair in UTF-16") << "\xFF\xFE"
                                                         "a\x00\x3D\xD8"_ba
                                                      << utf16 << qsizetype{1};
  QTest::newRow("C13: a quote that is not closed")
      << "x,y\n\"abc,1"_ba << CsvFormat{} << qsizetype{1};
  QTest::newRow("E1: a byte that Windows-1252 lacks")
      << "a\x81\n"_ba << CsvFormat{.encoding = CsvEncoding::Windows1252}
      << qsizetype{0};
}

void tst_CsvTable::fileReadWithALossIsReadOnly() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvFormat, format);
  QFETCH(qsizetype, records);

  CsvTable table(bytes, format);

  QVERIFY(!table.isWritable());
  QCOMPARE(table.recordCount(), records);
  QVERIFY(!table.bytes().has_value());
  QVERIFY(!table.setValue({.record = 0, .column = 0}, u"z"_s).has_value());
}

void tst_CsvTable::editChangesOneRecord_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<CsvFormat>("format");
  QTest::addColumn<CsvCell>("cell");
  QTest::addColumn<QString>("value");
  QTest::addColumn<QByteArray>("expected");

  const CsvFormat doubled;
  const CsvFormat backslash{.quotes = CsvQuotes::Backslash};
  const CsvFormat bare{.separator = CsvSeparator::Semicolon,
                       .quotes = CsvQuotes::None};
  const CsvCell first{.record = 0, .column = 0};
  const CsvCell second{.record = 0, .column = 1};

  QTest::newRow("C20: one line of a CR LF file keeps 007 and 2.50")
      << "code,price,name\r\n007,2.50,a\r\n008,3.75,b\r\n"_ba << doubled
      << CsvCell{.record = 1, .column = 2} << u"z"_s
      << "code,price,name\r\n007,2.50,z\r\n008,3.75,b\r\n"_ba;
  QTest::newRow("C21: the other fields keep their quotes")
      << "\"1\",\"a b\",\"3\"\n"_ba << doubled
      << CsvCell{.record = 0, .column = 2} << u"4"_s
      << "\"1\",\"a b\",\"4\"\n"_ba;
  QTest::newRow("C24: a cell after the end of a short record")
      << "a,b,c\nd\ne\nf,g,h\n"_ba << doubled
      << CsvCell{.record = 1, .column = 2} << u"x"_s
      << "a,b,c\nd,,x\ne\nf,g,h\n"_ba;
  QTest::newRow("a separator gets quotes")
      << "a,b\n"_ba << doubled << second << u"x,y"_s << "a,\"x,y\"\n"_ba;
  QTest::newRow("a quote is doubled")
      << "a,b\n"_ba << doubled << second << uR"(x"y)"_s << "a,\"x\"\"y\"\n"_ba;
  QTest::newRow("a quote and a backslash get a backslash")
      << "a,b\n"_ba << backslash << second << uR"(x"y\z)"_s
      << R"(a,"x\"y\\z")"
         "\n"_ba;
  QTest::newRow("a space at an end gets quotes")
      << "a,b\n"_ba << doubled << second << u" x"_s << "a,\" x\"\n"_ba;
  QTest::newRow("a line break gets quotes")
      << "a,b\r\n"_ba << doubled << second << u"x\ny"_s << "a,\"x\ny\"\r\n"_ba;
  QTest::newRow("an empty value gets no quotes")
      << "a,b\n"_ba << doubled << first << QString() << ",b\n"_ba;
  QTest::newRow("a field with quotes keeps them when empty")
      << "\"a\",b\n"_ba << doubled << first << QString() << "\"\",b\n"_ba;
  QTest::newRow("a quote with no style")
      << "a;b\n"_ba << bare << second << uR"(x"y)"_s << "a;x\"y\n"_ba;
  QTest::newRow("the last cell of a file of one column is cleared")
      << "a\nx"_ba << doubled << CsvCell{.record = 1, .column = 0} << QString()
      << "a\n\n"_ba;
  QTest::newRow("the only cell of the last record is cleared")
      << "a,b\nx"_ba << doubled << CsvCell{.record = 1, .column = 0}
      << QString() << "a,b\n\n"_ba;
  QTest::newRow("a record after a CR is cleared")
      << "a\rb\n"_ba << doubled << CsvCell{.record = 1, .column = 0}
      << QString() << "a\r\r\n"_ba;
  QTest::newRow("the last record after a CR is cleared")
      << "a\rx"_ba << doubled << CsvCell{.record = 1, .column = 0} << QString()
      << "a\r\r"_ba;
}

void tst_CsvTable::editChangesOneRecord() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvFormat, format);
  QFETCH(CsvCell, cell);
  QFETCH(QString, value);
  QFETCH(QByteArray, expected);
  CsvTable table(bytes, format);

  QVERIFY(made(table, table.setValue(cell, value)).has_value());

  QCOMPARE(bytesOf(table), expected);
  QCOMPARE(table.value(cell), value);
  QCOMPARE(CsvTable(expected, format).recordCount(), table.recordCount());
}

void tst_CsvTable::newRecordTakesTheLineEndOfItsPlace_data() {
  addCommandColumns();

  QTest::newRow("C25: two rows after a last record with no line end")
      << "a,b\r\nc,d"_ba << Command([](CsvTable &table) {
           const auto first =
               made(table, table.insertRows({.first = 2, .count = 1}));
           return first
                      ? made(table, table.insertRows({.first = 3, .count = 1}))
                      : first;
         })
      << "a,b\r\nc,d\r\n,\r\n,\r\n"_ba;
  QTest::newRow("a row in the middle of a CR LF file")
      << "a,b\r\nc,d\r\n"_ba << inserting({.first = 1, .count = 1})
      << "a,b\r\n,\r\nc,d\r\n"_ba;
  QTest::newRow("a first row takes the line end after it")
      << "a\nb\r\nc"_ba << inserting({.first = 0, .count = 1})
      << "\na\nb\r\nc"_ba;
  QTest::newRow("a row after the only record")
      << "a,b"_ba << inserting({.first = 1, .count = 1}) << "a,b\n,\n"_ba;
  QTest::newRow("two rows in a CR file")
      << "a\rb\r"_ba << inserting({.first = 2, .count = 2}) << "a\rb\r\r\r"_ba;
  QTest::newRow("a row above the empty record of an empty file")
      << ""_ba << inserting({.first = 0, .count = 1}) << "\n\n"_ba;
  QTest::newRow("pasted rows")
      << "a,b,c\r\nd,e,f"_ba
      << pasting(2, {{u"p"_s}, {u"q"_s, u"r"_s, u"s"_s, u"t"_s}})
      << "a,b,c\r\nd,e,f\r\np,,\r\nq,r,s,t\r\n"_ba;
}

void tst_CsvTable::newRecordTakesTheLineEndOfItsPlace() {
  compareAfterCommand();
}

void tst_CsvTable::columnCommandLeavesShortRecords_data() {
  addCommandColumns();

  const QByteArray file = "a,b,c\nd\ne,f,g\n"_ba;
  QTest::newRow("C47: a column after the last one")
      << file << insertingColumns({.first = 3, .count = 1})
      << "a,b,c,\nd\ne,f,g,\n"_ba;
  QTest::newRow("a column after the first one")
      << file << insertingColumns({.first = 1, .count = 1})
      << "a,,b,c\nd,\ne,,f,g\n"_ba;
  QTest::newRow("two columns first")
      << file << insertingColumns({.first = 0, .count = 2})
      << ",,a,b,c\n,,d\n,,e,f,g\n"_ba;
  QTest::newRow("the last column goes")
      << file << removingColumns({.first = 2, .count = 1})
      << "a,b\nd\ne,f\n"_ba;
  QTest::newRow("the second column goes")
      << file << removingColumns({.first = 1, .count = 1})
      << "a,c\nd\ne,g\n"_ba;
  QTest::newRow("the first column moves right")
      << file << movingColumns({.first = 0, .count = 1}, 1)
      << "b,a,c\n,d\nf,e,g\n"_ba;
  QTest::newRow("the last column moves left")
      << file << movingColumns({.first = 2, .count = 1}, 1)
      << "a,c,b\nd\ne,g,f\n"_ba;
  QTest::newRow("the first column goes from a last record of one field")
      << "a,b\nc"_ba << removingColumns({.first = 0, .count = 1}) << "b\n\n"_ba;
  QTest::newRow("the first column goes from a record after a CR")
      << "a,b\rc\n"_ba << removingColumns({.first = 0, .count = 1})
      << "b\r\r\n"_ba;
}

void tst_CsvTable::columnCommandLeavesShortRecords() { compareAfterCommand(); }

void tst_CsvTable::lastRecordMovesUpWithALineEnd_data() {
  addCommandColumns();

  QTest::newRow("up by one")
      << "a\r\nb\r\nc"_ba << moving({.first = 2, .count = 1}, 1)
      << "a\r\nc\r\nb\r\n"_ba;
  QTest::newRow("to the top of two records")
      << "a\nb"_ba << moving({.first = 1, .count = 1}, 0) << "b\na\n"_ba;
  QTest::newRow("with the record before it")
      << "a\nb\nc"_ba << moving({.first = 1, .count = 2}, 0) << "b\nc\na\n"_ba;
  QTest::newRow("the first record moves to the end")
      << "a\nb\nc"_ba << moving({.first = 0, .count = 1}, 2) << "b\nc\na\n"_ba;
  QTest::newRow("an empty record moves after a CR")
      << "a\rb\n\n"_ba << moving({.first = 2, .count = 1}, 1)
      << "a\r\r\nb\n"_ba;
}

void tst_CsvTable::lastRecordMovesUpWithALineEnd() { compareAfterCommand(); }

void tst_CsvTable::valueThatDoesNotFitIsRefused_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<CsvFormat>("format");
  QTest::addColumn<Command>("command");

  const QByteArray semicolons = "x;y\n1;2\n"_ba;
  const CsvFormat bare{.separator = CsvSeparator::Semicolon,
                       .quotes = CsvQuotes::None,
                       .decimal = CsvDecimal::Comma,
                       .header = CsvHeader::On};
  const CsvCell row{.record = 1, .column = 0};
  const CsvCell first{.record = 0, .column = 0};
  const CsvFormat windows1252{.encoding = CsvEncoding::Windows1252};

  QTest::newRow("C22: a separator with no quotes")
      << semicolons << bare << setting(row, u"a;b"_s);
  QTest::newRow("a line break with no quotes")
      << semicolons << bare << setting(row, u"a\nb"_s);
  QTest::newRow("a CR with no quotes")
      << semicolons << bare << setting(row, u"a\rb"_s);
  QTest::newRow("a pasted separator with no quotes")
      << semicolons << bare << pasting(2, {{u"a;b"_s}});
  QTest::newRow("C23: a Chinese character in Windows-1252")
      << "Citt\xE0,Prezzo\n"_ba << windows1252 << setting(first, u"中"_s);
  QTest::newRow("the euro in ISO-8859-1")
      << "a,b\n"_ba << CsvFormat{.encoding = CsvEncoding::Latin1}
      << setting(first, u"€"_s);
  QTest::newRow("an emoji in Windows-1252")
      << "a,b\n"_ba << windows1252 << setting(first, u"\U0001F600"_s);
  QTest::newRow("half of a surrogate pair in UTF-8")
      << "a,b\n"_ba << CsvFormat{}
      << setting(first, QString(QChar(char16_t{0xD83D})));
}

void tst_CsvTable::valueThatDoesNotFitIsRefused() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvFormat, format);
  QFETCH(Command, command);
  CsvTable table(bytes, format);

  QVERIFY(!command(table).has_value());

  QCOMPARE(bytesOf(table), bytes);
}

void tst_CsvTable::refusedCommandChangesNothing_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<Command>("command");

  const QByteArray file = "a,b\nc,d\n"_ba;
  QTest::newRow("every row removed")
      << file << removing({.first = 0, .count = 2});
  QTest::newRow("every column removed")
      << file << removingColumns({.first = 0, .count = 2});
  QTest::newRow("a row after the end")
      << file << inserting({.first = 3, .count = 1});
  QTest::newRow("a cell after the last column")
      << file << setting({.record = 0, .column = 2}, u"x"_s);
}

void tst_CsvTable::refusedCommandChangesNothing() {
  QFETCH(QByteArray, bytes);
  QFETCH(Command, command);
  CsvTable table(bytes, CsvFormat{});

  QVERIFY(!command(table).has_value());

  QCOMPARE(bytesOf(table), bytes);
}

void tst_CsvTable::quotedLineBreakStaysInItsCell_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<CsvCell>("cell");
  QTest::addColumn<QString>("value");
  QTest::addColumn<QByteArray>("expected");

  const QByteArray file = "a,\"b\nc\",d\ne,f,g\n"_ba;
  QTest::newRow("a cell after the line break")
      << file << CsvCell{.record = 0, .column = 2} << u"x"_s
      << "a,\"b\nc\",x\ne,f,g\n"_ba;
  QTest::newRow("the cell with the line break")
      << file << CsvCell{.record = 0, .column = 1} << u"y\r\nz"_s
      << "a,\"y\r\nz\",d\ne,f,g\n"_ba;
  QTest::newRow("the record after a CR LF line break")
      << "a,\"b\r\nc\",d\r\ne,f,g\r\n"_ba << CsvCell{.record = 1, .column = 0}
      << u"x"_s << "a,\"b\r\nc\",d\r\nx,f,g\r\n"_ba;
}

void tst_CsvTable::quotedLineBreakStaysInItsCell() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvCell, cell);
  QFETCH(QString, value);
  QFETCH(QByteArray, expected);
  CsvTable table(bytes, CsvFormat{});

  QVERIFY(made(table, table.setValue(cell, value)).has_value());

  QCOMPARE(bytesOf(table), expected);
  QCOMPARE(table.recordCount(), qsizetype{2});
}

void tst_CsvTable::undoGivesTheBytesBack_data() {
  addCommandColumns();
  QTest::addColumn<CsvChange::Kind>("kind");
  QTest::addColumn<CsvRange>("range");
  QTest::addColumn<qsizetype>("destination");

  QTest::newRow("a cell") << "a,b\nc,d\n"_ba
                          << setting({.record = 1, .column = 1}, u"x"_s)
                          << "a,b\nc,x\n"_ba << CsvChange::Kind::Values
                          << CsvRange{.first = 1, .count = 1} << qsizetype{0};
  QTest::newRow("a cell set to its own value gives an empty change")
      << "a,b\nc,d\n"_ba << setting({.record = 1, .column = 1}, u"d"_s)
      << "a,b\nc,d\n"_ba << CsvChange::Kind::Values
      << CsvRange{.first = 0, .count = 0} << qsizetype{0};
  QTest::newRow("a cell after the end of a short record")
      << "a,b,c\nd\n"_ba << setting({.record = 1, .column = 2}, u"x"_s)
      << "a,b,c\nd,,x\n"_ba << CsvChange::Kind::Values
      << CsvRange{.first = 1, .count = 1} << qsizetype{0};
  QTest::newRow("rows after a last record with no line end")
      << "a\r\nb"_ba << inserting({.first = 2, .count = 2})
      << "a\r\nb\r\n\r\n\r\n"_ba << CsvChange::Kind::RemoveRows
      << CsvRange{.first = 2, .count = 2} << qsizetype{0};
  QTest::newRow("a pasted row with a new column")
      << "a,b\nc,d"_ba << pasting(2, {{u"p"_s, u"q"_s, u"r"_s}})
      << "a,b\nc,d\np,q,r\n"_ba << CsvChange::Kind::RemoveRows
      << CsvRange{.first = 2, .count = 1} << qsizetype{0};
  QTest::newRow("rows removed")
      << "a\nb\nc\nd"_ba << removing({.first = 1, .count = 2}) << "a\nd"_ba
      << CsvChange::Kind::InsertRows << CsvRange{.first = 1, .count = 2}
      << qsizetype{0};
  QTest::newRow("the record between a CR and an empty record removed")
      << "a\rb\n\n"_ba << removing({.first = 1, .count = 1}) << "a\r\r\n"_ba
      << CsvChange::Kind::InsertRows << CsvRange{.first = 1, .count = 1}
      << qsizetype{0};
  QTest::newRow("the last record moved up")
      << "a\r\nb\r\nc"_ba << moving({.first = 2, .count = 1}, 1)
      << "a\r\nc\r\nb\r\n"_ba << CsvChange::Kind::MoveRows
      << CsvRange{.first = 1, .count = 1} << qsizetype{2};
  QTest::newRow("a column inserted")
      << "a,b\nc\n"_ba << insertingColumns({.first = 1, .count = 1})
      << "a,,b\nc,\n"_ba << CsvChange::Kind::RemoveColumns
      << CsvRange{.first = 1, .count = 1} << qsizetype{0};
  QTest::newRow("a column removed")
      << "a,b\nc\n"_ba << removingColumns({.first = 0, .count = 1})
      << "b\n\n"_ba << CsvChange::Kind::InsertColumns
      << CsvRange{.first = 0, .count = 1} << qsizetype{0};
  QTest::newRow("a column moved")
      << "a,b\nc\n"_ba << movingColumns({.first = 0, .count = 1}, 1)
      << "b,a\n,c\n"_ba << CsvChange::Kind::MoveColumns
      << CsvRange{.first = 1, .count = 1} << qsizetype{0};
}

void tst_CsvTable::undoGivesTheBytesBack() {
  QFETCH(QByteArray, bytes);
  QFETCH(Command, command);
  QFETCH(QByteArray, expected);
  QFETCH(CsvChange::Kind, kind);
  QFETCH(CsvRange, range);
  QFETCH(qsizetype, destination);
  CsvTable table(bytes, CsvFormat{});

  const std::expected<CsvChange, CsvRefusal> undo = command(table);
  QVERIFY(undo.has_value());
  QCOMPARE(bytesOf(table), expected);
  QCOMPARE(undo->kind(), kind);
  QCOMPARE(undo->range(), range);
  QCOMPARE(undo->destination(), destination);

  const CsvChange redo = table.apply(*undo);
  QCOMPARE(bytesOf(table), bytes);

  table.apply(redo);
  QCOMPARE(bytesOf(table), expected);
}

void tst_CsvTable::convertWritesEachRecordFull_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<CsvFormat>("target");
  QTest::addColumn<QByteArray>("copy");

  QTest::newRow("C33: separator and decimal sign")
      << "x,y\n1,2.50"_ba
      << CsvFormat{.separator = CsvSeparator::Semicolon,
                   .decimal = CsvDecimal::Comma,
                   .header = CsvHeader::On}
      << "x;y\n1;2,50\n"_ba;
  QTest::newRow("short records get their empty fields")
      << "a,b,c\nd\n"_ba << CsvFormat{} << "a,b,c\nd,,\n"_ba;
  QTest::newRow("header off leaves the titles out")
      << "x,y\n1,2.50"_ba << CsvFormat{} << "1,2.50\n"_ba;
  QTest::newRow("quotes only where a value needs them")
      << "\"a\",\"b,c\"\r\n\"1\",\"2\"\r\n"_ba
      << CsvFormat{.header = CsvHeader::On} << "a,\"b,c\"\n1,2\n"_ba;
  QTest::newRow("UTF-16 LE with its byte order mark")
      << "a,b\n"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf16Le, .header = CsvHeader::On}
      << "\xFF\xFE"
         "a\x00,\x00"
         "b\x00\n\x00"_ba;
  QTest::newRow("Windows-1252 from UTF-8")
      << "Citt\xC3\xA0,\xE2\x82\xAC\n"_ba
      << CsvFormat{.encoding = CsvEncoding::Windows1252,
                   .header = CsvHeader::On}
      << "Citt\xE0,\x80\n"_ba;
}

void tst_CsvTable::convertWritesEachRecordFull() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvFormat, target);
  QFETCH(QByteArray, copy);
  const CsvTable table(bytes, detectCsvFormat(bytes));

  QCOMPARE(table.converted(target).value_or(QByteArray()), copy);
  QCOMPARE(bytesOf(table), bytes);
}

void tst_CsvTable::convertChangesNoText() {
  const CsvTable table("1.2.3,00012,2.50,-1.5e3,v1.2, 7.5 \n"_ba, CsvFormat{});

  const auto copy = table.converted(
      {.separator = CsvSeparator::Semicolon, .decimal = CsvDecimal::Comma});

  QCOMPARE(copy.value_or(QByteArray()),
           "1.2.3;00012;2,50;-1,5e3;v1.2;\" 7,5 \"\n"_ba);
}

void tst_CsvTable::convertNamesTheCellThatDoesNotFit_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<CsvFormat>("target");
  QTest::addColumn<CsvCell>("cell");

  QTest::newRow("C23: a Chinese character in Windows-1252")
      << "a,b\nc,\xE4\xB8\xAD\n"_ba
      << CsvFormat{.encoding = CsvEncoding::Windows1252}
      << CsvCell{.record = 1, .column = 1};
  QTest::newRow("a separator with no quotes")
      << "a,\"b;c\"\n"_ba
      << CsvFormat{.separator = CsvSeparator::Semicolon,
                   .quotes = CsvQuotes::None}
      << CsvCell{.record = 0, .column = 1};
}

void tst_CsvTable::convertNamesTheCellThatDoesNotFit() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvFormat, target);
  QFETCH(CsvCell, cell);
  const CsvTable table(bytes, CsvFormat{});

  const auto copy = table.converted(target);

  QVERIFY(!copy.has_value());
  QCOMPARE(copy.error().cell, std::optional(cell));
}

void tst_CsvTable::commandPastTheLimitsIsRefused_data() {
  QTest::addColumn<Command>("command");

  constexpr qsizetype huge = qsizetype{1} << 31;
  constexpr qsizetype pastRowLimit = 1'048'577;
  QTest::newRow("2^31 rows") << inserting({.first = 0, .count = huge});
  QTest::newRow("2^31 columns")
      << insertingColumns({.first = 0, .count = huge});
  QTest::newRow("1,048,577 pasted lines")
      << pasting(0, QList<QStringList>(pastRowLimit, QStringList{u"x"_s}));
}

void tst_CsvTable::commandPastTheLimitsIsRefused() {
  QFETCH(Command, command);
  const QByteArray file = "a,b\n"_ba;
  CsvTable table(file, CsvFormat{});

  QVERIFY(!command(table).has_value());

  QCOMPARE(bytesOf(table), file);
}

QTEST_GUILESS_MAIN(tst_CsvTable)
#include "tst_csvtable.moc"
