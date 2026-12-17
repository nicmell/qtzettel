#include "filenames.h"
#include "formatregistry.h"
#include "markdownformat.h"
#include "noteformats.h"
#include "repository.h"
#include "testhelpers.h"

#include <StorageKit/Dir.h>
#include <StorageKit/File.h>

#include <QLocale>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QtClassHelperMacros>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

class DefaultLocale {
public:
  explicit DefaultLocale(const QLocale &locale) { QLocale::setDefault(locale); }
  ~DefaultLocale() { QLocale::setDefault(m_previous); }
  Q_DISABLE_COPY_MOVE(DefaultLocale)

private:
  QLocale m_previous;
};

} // namespace

class tst_FileNames : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void forbiddenCharactersBecomeUnderscores_data();
  void forbiddenCharactersBecomeUnderscores();
  void namesThatDifferOnlyInCaseAreOneName();
  void namesInTwoUnicodeFormsAreOneName();
  void leadingDotBecomesAnUnderscore_data();
  void leadingDotBecomesAnUnderscore();
  void newNoteNameIsTheSameInEveryLocale();
  void renameKeepsTheExtensionOfEachFormat_data();
  void renameKeepsTheExtensionOfEachFormat();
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

void tst_FileNames::newNoteNameIsTheSameInEveryLocale() {
  const DefaultLocale italian(QLocale(QLocale::Italian, QLocale::Italy));
  RepositoryProperties properties;
  properties.dateFormat = u"ddd d MMM"_s;

  QCOMPARE(
      FileNames::newNoteName(u"Budget", properties, thursdayMorning()).fileName,
      u"Thu 5 Mar Budget.md"_s);
}

void tst_FileNames::renameKeepsTheExtensionOfEachFormat_data() {
  QTest::addColumn<QString>("name");
  QTest::addColumn<QString>("renamed");
  QTest::newRow("note") << u"data.md"_s << u"figures.md"_s;
  QTest::newRow("table") << u"data.csv"_s << u"figures.csv"_s;
}

void tst_FileNames::renameKeepsTheExtensionOfEachFormat() {
  QFETCH(QString, name);
  QFETCH(QString, renamed);
  FormatRegistry formats;
  QVERIFY(formats.add(std::make_unique<MarkdownFormat>()));
  QVERIFY(formats.add(
      std::make_unique<TestFormat>(u"table"_s, QStringList{u"csv"_s})));
  const QTemporaryDir root;
  QVERIFY(writeFile(root.filePath(name), "a"));
  const StorageKit::FileInfo entry =
      StorageKit::File(StorageKit::Dir(QUrl::fromLocalFile(root.path())), name)
          .fileInfo();

  QCOMPARE(FileNames::typedName(entry, u"figures", formats), renamed);
}

QTEST_GUILESS_MAIN(tst_FileNames)
#include "tst_filenames.moc"
