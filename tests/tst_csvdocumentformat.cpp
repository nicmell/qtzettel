#include "csvdocumentformat.h"
#include "documentfacts.h"

#include <QBuffer>
#include <QByteArray>
#include <QIODevice>
#include <QLocale>
#include <QString>
#include <QTest>

#include <atomic>

using namespace Qt::StringLiterals;

class tst_CsvDocumentFormat : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void factsDescribeTheTable_data();
  void factsDescribeTheTable();
  void previewOfOneRowSaysRow();
};

void tst_CsvDocumentFormat::initTestCase() {
  QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
}

void tst_CsvDocumentFormat::factsDescribeTheTable_data() {
  QTest::addColumn<QString>("fileName");
  QTest::addColumn<QByteArray>("bytes");
  QTest::addColumn<QString>("title");
  QTest::addColumn<QString>("preview");
  QTest::addColumn<QString>("text");

  QTest::newRow("a header")
      << u"people.csv"_s << "name,age\nAnna,30\nBruno,41\n"_ba << u"people"_s
      << u"2 columns, 2 rows"_s << u"name age Anna 30 Bruno 41"_s;
  QTest::newRow("no header and a quoted value")
      << u"data.tsv"_s << "1\t2\n3\t\"4\"\n"_ba << u"data"_s
      << u"2 columns, 2 rows"_s << u"1 2 3 4"_s;
  QTest::newRow("an error after the records of the detection")
      << u"broken.csv"_s << "\"a,b\",c\n1,2\n3,4\n5,6\n7,8\n9,\"x\n"_ba
      << u"broken"_s << u"29 bytes"_s << u"a,b c 1 2 3 4 5 6 7 8"_s;
}

void tst_CsvDocumentFormat::factsDescribeTheTable() {
  QFETCH(QString, fileName);
  QFETCH(QByteArray, bytes);
  QFETCH(QString, title);
  QFETCH(QString, preview);
  QFETCH(QString, text);
  QBuffer file(&bytes);
  QVERIFY(file.open(QIODevice::ReadOnly));
  const std::atomic_bool cancelled{false};

  const DocumentFacts facts =
      CsvDocumentFormat().readFacts({.fileName = fileName,
                                     .modified = {},
                                     .file = &file,
                                     .cancelled = &cancelled},
                                    {});

  QCOMPARE(facts.title, title);
  QCOMPARE(facts.preview, preview);
  QCOMPARE(facts.text, text);
}

void tst_CsvDocumentFormat::previewOfOneRowSaysRow() {
  QByteArray bytes = "1\n"_ba;
  QBuffer file(&bytes);
  QVERIFY(file.open(QIODevice::ReadOnly));
  const std::atomic_bool cancelled{false};

  const DocumentFacts facts =
      CsvDocumentFormat().readFacts({.fileName = u"one.csv"_s,
                                     .modified = {},
                                     .file = &file,
                                     .cancelled = &cancelled},
                                    {});

  QCOMPARE(facts.preview, u"1 column, 1 row"_s);
}

QTEST_GUILESS_MAIN(tst_CsvDocumentFormat)
#include "tst_csvdocumentformat.moc"
