#include "filenames.h"

#include <QTest>

using namespace Qt::StringLiterals;

class tst_FileNames : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void forbiddenCharactersBecomeUnderscores_data();
  void forbiddenCharactersBecomeUnderscores();
  void namesThatDifferOnlyInCaseAreOneName();
  void namesInTwoUnicodeFormsAreOneName();
  void leadingDotBecomesAnUnderscore_data();
  void leadingDotBecomesAnUnderscore();
};

void tst_FileNames::forbiddenCharactersBecomeUnderscores_data() {
  QTest::addColumn<QString>("title");
  QTest::addColumn<QString>("name");
  QTest::newRow("forbidden characters")
      << u"a/b\\c<d>e:f\"g|h?i*j%k"_s << u"a_b_c_d_e_f_g_h_i_j_k"_s;
  QTest::newRow("control characters") << u"a\x01"
                                         "b\tc\x7f"
                                         "d\x9f"
                                         "e"_s
                                      << u"a_b_c_d_e"_s;
  QTest::newRow("other characters stay")
      << u"#&!@[](),~ \u00e9 \u4e2d \U0001F600"_s
      << u"#&!@[](),~ \u00e9 \u4e2d \U0001F600"_s;
}

void tst_FileNames::forbiddenCharactersBecomeUnderscores() {
  QFETCH(QString, title);
  QFETCH(QString, name);
  QCOMPARE(FileNames::replaceForbidden(title), name);
}

void tst_FileNames::namesThatDifferOnlyInCaseAreOneName() {
  FileNames names({u"Note.md"_s});
  QCOMPARE(names.takeFileName(u"note.md"), u"note 2.md"_s);
}

void tst_FileNames::namesInTwoUnicodeFormsAreOneName() {
  FileNames names({u"Cafe\u0301.md"_s});
  QCOMPARE(names.takeFileName(u"Caf\u00e9.md"), u"Caf\u00e9 2.md"_s);
}

void tst_FileNames::leadingDotBecomesAnUnderscore_data() {
  QTest::addColumn<QString>("title");
  QTest::addColumn<QString>("name");
  QTest::newRow("title") << u".NET notes"_s << u"_NET notes"_s;
  QTest::newRow("folder") << u".archive"_s << u"_archive"_s;
  QTest::newRow("dot inside") << u"v1.2"_s << u"v1.2"_s;
}

void tst_FileNames::leadingDotBecomesAnUnderscore() {
  QFETCH(QString, title);
  QFETCH(QString, name);
  QCOMPARE(FileNames::replaceForbidden(title), name);
}

QTEST_GUILESS_MAIN(tst_FileNames)
#include "tst_filenames.moc"
