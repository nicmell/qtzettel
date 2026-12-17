#include "formatregistry.h"
#include "noteformats.h"

#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

class tst_FormatRegistry : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void secondFormatWithAnExtensionIsRefused();
  void extensionMatchesInAnyCase();
  void nameWithNoExtensionHasNoFormat();
};

void tst_FormatRegistry::secondFormatWithAnExtensionIsRefused() {
  FormatRegistry formats;
  QVERIFY(formats.add(
      std::make_unique<TestFormat>(u"table"_s, QStringList{u"csv"_s})));

  QVERIFY(!formats.add(std::make_unique<TestFormat>(
      u"sheet"_s, QStringList{u"tsv"_s, u"csv"_s})));
  QCOMPARE(idOf(formats.formatOf(u"data.csv")), u"table"_s);
  QCOMPARE(idOf(formats.formatOf(u"data.tsv")), QString());
}

void tst_FormatRegistry::extensionMatchesInAnyCase() {
  FormatRegistry formats;
  QVERIFY(formats.add(
      std::make_unique<TestFormat>(u"image"_s, QStringList{u"png"_s})));

  QCOMPARE(idOf(formats.formatOf(u"FOTO.PNG")), u"image"_s);
}

void tst_FormatRegistry::nameWithNoExtensionHasNoFormat() {
  FormatRegistry formats;
  QVERIFY(formats.add(
      std::make_unique<TestFormat>(u"table"_s, QStringList{u"csv"_s})));

  QCOMPARE(formats.formatOf(u"csv"), nullptr);
}

QTEST_GUILESS_MAIN(tst_FormatRegistry)
#include "tst_formatregistry.moc"
