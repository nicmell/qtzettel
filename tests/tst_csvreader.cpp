#include "csvformat.h"
#include "csvreader.h"
#include "csvtesting.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QTest>

using namespace Qt::StringLiterals;

class tst_CsvReader : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void readsRecords_data();
  void readsRecords();
  void errorNamesItsPlace_data();
  void errorNamesItsPlace();
};

void tst_CsvReader::readsRecords_data() {
  QTest::addColumn<QString>("text");
  QTest::addColumn<CsvQuotes>("quotes");
  QTest::addColumn<QList<QStringList>>("cells");

  QTest::newRow("C09: empty lines")
      << u"1\n2\n\n\n5\n6\n"_s << CsvQuotes::Doubled
      << QList<QStringList>{{u"1"_s},    {u"2"_s}, {QString()},
                            {QString()}, {u"5"_s}, {u"6"_s}};
  QTest::newRow("C10: two quotes for one")
      << uR"("a""b",c)"_s << CsvQuotes::Doubled
      << QList<QStringList>{{uR"(a"b)"_s, u"c"_s}};
  QTest::newRow("C11: backslash before a quote")
      << uR"("a\"b",c)"_s << CsvQuotes::Backslash
      << QList<QStringList>{{uR"(a"b)"_s, u"c"_s}};
  QTest::newRow("C15: quotes are literal with no style")
      << uR"("a",b)"_s << CsvQuotes::None
      << QList<QStringList>{{uR"("a")"_s, u"b"_s}};
  QTest::newRow("C17: CR LF, CR and LF end records")
      << u"a,b\r\nc,d\re,f\n"_s << CsvQuotes::Doubled
      << QList<QStringList>{
             {u"a"_s, u"b"_s}, {u"c"_s, u"d"_s}, {u"e"_s, u"f"_s}};
  QTest::newRow("C18: U+2028 ends no record")
      << u"a\u2028b"_s << CsvQuotes::Doubled
      << QList<QStringList>{{u"a\u2028b"_s}};
}

void tst_CsvReader::readsRecords() {
  QFETCH(QString, text);
  QFETCH(CsvQuotes, quotes);
  QFETCH(QList<QStringList>, cells);

  const CsvReading reading = readCsv(text, CsvSeparator::Comma, quotes);

  QVERIFY(!reading.error);
  QCOMPARE(reading.cells, cells);
}

void tst_CsvReader::errorNamesItsPlace_data() {
  QTest::addColumn<QString>("text");
  QTest::addColumn<QList<QStringList>>("cells");
  QTest::addColumn<CsvError::Kind>("kind");
  QTest::addColumn<qsizetype>("record");
  QTest::addColumn<qsizetype>("field");

  QTest::newRow("C13: quote not closed in row 2")
      << u"x,y\n\"abc,1"_s << QList<QStringList>{{u"x"_s, u"y"_s}}
      << CsvError::Kind::OpenQuote << qsizetype{2} << qsizetype{1};
  QTest::newRow("C14: quote inside a field")
      << uR"(ab"c,d)"_s << QList<QStringList>() << CsvError::Kind::StrayQuote
      << qsizetype{1} << qsizetype{1};
  QTest::newRow("C16: text after a closing quote")
      << uR"("a"b",c)"_s << QList<QStringList>() << CsvError::Kind::OpenQuote
      << qsizetype{1} << qsizetype{1};
  QTest::newRow("quote not closed in column 3")
      << u"a,b,c\n1,2,\"3"_s << QList<QStringList>{{u"a"_s, u"b"_s, u"c"_s}}
      << CsvError::Kind::OpenQuote << qsizetype{2} << qsizetype{3};
}

void tst_CsvReader::errorNamesItsPlace() {
  QFETCH(QString, text);
  QFETCH(QList<QStringList>, cells);
  QFETCH(CsvError::Kind, kind);
  QFETCH(qsizetype, record);
  QFETCH(qsizetype, field);

  const CsvReading reading =
      readCsv(text, CsvSeparator::Comma, CsvQuotes::Doubled);

  QCOMPARE(reading.cells, cells);
  QVERIFY(reading.error);
  QCOMPARE(reading.error->kind, kind);
  QCOMPARE(reading.error->record, record);
  QCOMPARE(reading.error->field, field);
}

QTEST_GUILESS_MAIN(tst_CsvReader)
#include "tst_csvreader.moc"
