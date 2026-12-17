#include "csvdetector.h"
#include "csvencoding.h"
#include "csvformat.h"
#include "csvtesting.h"

#include <QByteArray>
#include <QList>
#include <QLocale>
#include <QScopeGuard>
#include <QString>
#include <QStringList>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

// The cells of `bytes`, read in the format that the detection gives.
QList<QStringList> cellsOf(const QByteArray &bytes, const CsvFormat &format) {
  const CsvText text = decodeCsv(bytes, format.encoding);
  return readCsv(text.text, format.separator, format.quotes).cells;
}

} // namespace

class tst_CsvDetector : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void detectsTheFormat_data();
  void detectsTheFormat();
  void detectsTheEncoding_data();
  void detectsTheEncoding();
  void detectionDoesNotReadTheLocale_data();
  void detectionDoesNotReadTheLocale();
  void scoreCountsOnlyFiveRecords();
  void quotedSeparatorKeepsItsColumns_data();
  void quotedSeparatorKeepsItsColumns();
};

void tst_CsvDetector::detectsTheFormat_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<CsvFormat>("format");
  QTest::addColumn<QList<QStringList>>("cells");

  QTest::newRow("C01: commas and a header")
      << "a,b,c\n1,2,3\n4,5,6"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Comma,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::On}
      << QList<QStringList>{{u"a"_s, u"b"_s, u"c"_s},
                            {u"1"_s, u"2"_s, u"3"_s},
                            {u"4"_s, u"5"_s, u"6"_s}};
  QTest::newRow("C02: semicolons and decimal commas")
      << "Nome;Importo;Data\nRossi;12,50;2024-01-03\nBianchi;7,00;2024-02-11"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Semicolon,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Comma,
                   .header = CsvHeader::On}
      << QList<QStringList>{{u"Nome"_s, u"Importo"_s, u"Data"_s},
                            {u"Rossi"_s, u"12,50"_s, u"2024-01-03"_s},
                            {u"Bianchi"_s, u"7,00"_s, u"2024-02-11"_s}};
  QTest::newRow("C03: tabs and decimal points")
      << "x\ty\n1.5\t2.5"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Tab,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::On}
      << QList<QStringList>{{u"x"_s, u"y"_s}, {u"1.5"_s, u"2.5"_s}};
  QTest::newRow("C04: a number in the first record")
      << "1,nome\n2,Anna\n3,Bruno"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Comma,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::Off}
      << QList<QStringList>{
             {u"1"_s, u"nome"_s}, {u"2"_s, u"Anna"_s}, {u"3"_s, u"Bruno"_s}};
  QTest::newRow("C05: a shorter first record")
      << "name,age\nAnna,30,x\nBruno,41,y"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Comma,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::Off}
      << QList<QStringList>{{u"name"_s, u"age"_s},
                            {u"Anna"_s, u"30"_s, u"x"_s},
                            {u"Bruno"_s, u"41"_s, u"y"_s}};
  QTest::newRow("C12: a quote that the style \"\" cannot read")
      << "x,y\n\"abc,1"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Comma,
                   .quotes = CsvQuotes::None,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::On}
      << QList<QStringList>{{u"x"_s, u"y"_s}, {u"\"abc"_s, u"1"_s}};
  QTest::newRow("C40: longer records after the first")
      << "a,b\n1,2,3\n4,5,6"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Comma,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::Off}
      << QList<QStringList>{{u"a"_s, u"b"_s},
                            {u"1"_s, u"2"_s, u"3"_s},
                            {u"4"_s, u"5"_s, u"6"_s}};
  QTest::newRow("C40: a longer record adds its fields")
      << "a\nb,c,d\ne,f,g"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Comma,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::Off}
      << QList<QStringList>{
             {u"a"_s}, {u"b"_s, u"c"_s, u"d"_s}, {u"e"_s, u"f"_s, u"g"_s}};
  QTest::newRow("C40: equal records of one field add nothing")
      << "a,b\nc\nd"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Comma,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::Off}
      << QList<QStringList>{{u"a"_s, u"b"_s}, {u"c"_s}, {u"d"_s}};
  // More than the 1,048,576 units that the candidates read.
  const qsizetype longLength = 1'153'434;
  QTest::newRow("quoted field that the cut splits")
      << "a,b\n\""_ba + QByteArray(longLength, 'x') + "\",c\n"_ba
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Comma,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::On}
      << QList<QStringList>{{u"a"_s, u"b"_s},
                            {QString(longLength, u'x'), u"c"_s}};
  QTest::newRow("record that the cut splits")
      << "a,b\n"_ba + QByteArray("x;").repeated(longLength)
      << CsvFormat{.encoding = CsvEncoding::Utf8,
                   .separator = CsvSeparator::Comma,
                   .quotes = CsvQuotes::Doubled,
                   .decimal = CsvDecimal::Point,
                   .header = CsvHeader::On}
      << QList<QStringList>{{u"a"_s, u"b"_s}, {u"x;"_s.repeated(longLength)}};
}

void tst_CsvDetector::detectsTheFormat() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvFormat, format);
  QFETCH(QList<QStringList>, cells);

  const CsvFormat detected = detectCsvFormat(bytes);

  QCOMPARE(detected, format);
  QCOMPARE(cellsOf(bytes, detected), cells);
}

void tst_CsvDetector::detectsTheEncoding_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<CsvEncoding>("encoding");
  QTest::addColumn<QList<QStringList>>("cells");

  QTest::newRow("C06: Windows-1252")
      << "Citt\xE0,Prezzo\nPerch\xE8,\x80 5\n"_ba << CsvEncoding::Windows1252
      << QList<QStringList>{{u"Citt\u00E0"_s, u"Prezzo"_s},
                            {u"Perch\u00E8"_s, u"\u20AC 5"_s}};
  QTest::newRow("byte that Windows-1252 lacks")
      << "a\x81\xE8\n"_ba << CsvEncoding::Latin1
      << QList<QStringList>{{u"a\u0081\u00E8"_s}};
  const qsizetype fiveMiB = qsizetype{5} * 1024 * 1024;
  QTest::newRow("wrong UTF-8 byte after the first MiB")
      << QByteArray(fiveMiB, 'a') + "\xE8"_ba << CsvEncoding::Windows1252
      << QList<QStringList>{{QString(fiveMiB, u'a') + u"\u00E8"_s}};
  QTest::newRow("C07: UTF-8 with a byte order mark")
      << "\xEF\xBB\xBFName,Age\nAnna,30\n"_ba << CsvEncoding::Utf8
      << QList<QStringList>{{u"Name"_s, u"Age"_s}, {u"Anna"_s, u"30"_s}};
  QTest::newRow("C08: UTF-16 LE with a byte order mark")
      << "\xFF\xFE"
         "a\x00,\x00\xE8\x00\n\x00"_ba
      << CsvEncoding::Utf16Le << QList<QStringList>{{u"a"_s, u"\u00E8"_s}};
  QTest::newRow("UTF-32 LE, whose mark starts as the one of UTF-16 LE")
      << "\xFF\xFE\x00\x00"
         "a\x00\x00\x00"_ba
      << CsvEncoding::Utf32Le << QList<QStringList>{{u"a"_s}};
}

void tst_CsvDetector::detectsTheEncoding() {
  QFETCH(QByteArray, bytes);
  QFETCH(CsvEncoding, encoding);
  QFETCH(QList<QStringList>, cells);

  const CsvFormat detected = detectCsvFormat(bytes);

  QCOMPARE(detected.encoding, encoding);
  QCOMPARE(cellsOf(bytes, detected), cells);
}

void tst_CsvDetector::detectionDoesNotReadTheLocale_data() {
  QTest::addColumn<QLocale>("locale");

  QTest::newRow("Chinese") << QLocale(QLocale::Chinese, QLocale::China);
  QTest::newRow("Italian") << QLocale(QLocale::Italian, QLocale::Italy);
}

void tst_CsvDetector::detectionDoesNotReadTheLocale() {
  QFETCH(QLocale, locale);
  const QLocale previous;
  QLocale::setDefault(locale);
  const auto restore = qScopeGuard([&] { QLocale::setDefault(previous); });

  const CsvFormat detected = detectCsvFormat("a,b\n\"1,5\",\"2,5\"\n"_ba);

  QCOMPARE(detected, (CsvFormat{.encoding = CsvEncoding::Utf8,
                                .separator = CsvSeparator::Comma,
                                .quotes = CsvQuotes::Doubled,
                                .decimal = CsvDecimal::Comma,
                                .header = CsvHeader::On}));
}

void tst_CsvDetector::scoreCountsOnlyFiveRecords() {
  const QByteArray bytes =
      "a,b\n1,2\n3,4\n5,6\n7,8\n"
      "\"one; two; three; four; five; six; seven; eight; nine; ten; eleven; "
      "twelve; thirteen; fourteen; fifteen; sixteen; seventeen; eighteen; "
      "nineteen; twenty\",9\n"_ba;

  QCOMPARE(detectCsvFormat(bytes), (CsvFormat{.encoding = CsvEncoding::Utf8,
                                              .separator = CsvSeparator::Comma,
                                              .quotes = CsvQuotes::Doubled,
                                              .decimal = CsvDecimal::Point,
                                              .header = CsvHeader::On}));
}

void tst_CsvDetector::quotedSeparatorKeepsItsColumns_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<QList<QStringList>>("cells");

  QTest::newRow("commas in quotes")
      << "name,address,city\n"
         "\"Rossi, Mario\",\"Via Roma 1, int. 2\",\"Milano, MI\"\n"
         "\"Bianchi, Anna\",\"Via Po 3, int. 4\",\"Torino, TO\"\n"_ba
      << QList<QStringList>{
             {u"name"_s, u"address"_s, u"city"_s},
             {u"Rossi, Mario"_s, u"Via Roma 1, int. 2"_s, u"Milano, MI"_s},
             {u"Bianchi, Anna"_s, u"Via Po 3, int. 4"_s, u"Torino, TO"_s}};
  QTest::newRow("line ends in quotes")
      << "a,b,c\n\"p\nq\nr\ns\",t,u\n"_ba
      << QList<QStringList>{{u"a"_s, u"b"_s, u"c"_s},
                            {u"p\nq\nr\ns"_s, u"t"_s, u"u"_s}};
}

void tst_CsvDetector::quotedSeparatorKeepsItsColumns() {
  QFETCH(QByteArray, bytes);
  QFETCH(QList<QStringList>, cells);

  const CsvFormat detected = detectCsvFormat(bytes);

  QCOMPARE(detected, (CsvFormat{.encoding = CsvEncoding::Utf8,
                                .separator = CsvSeparator::Comma,
                                .quotes = CsvQuotes::Doubled,
                                .decimal = CsvDecimal::Point,
                                .header = CsvHeader::On}));
  QCOMPARE(cellsOf(bytes, detected), cells);
}

QTEST_GUILESS_MAIN(tst_CsvDetector)
#include "tst_csvdetector.moc"
