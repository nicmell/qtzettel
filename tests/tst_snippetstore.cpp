#include "snippetstore.h"
#include "testhelpers.h"

#include <QObject>
#include <QString>
#include <QTest>
#include <QUuid>

using namespace Qt::StringLiterals;

class tst_SnippetStore : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void snippetDateIsReplacedAtInsert();
  void uuidIsNewForEachInsert();
};

void tst_SnippetStore::init() { QTest::failOnWarning(); }

void tst_SnippetStore::snippetDateIsReplacedAtInsert() {
  const QString text =
      SnippetStore::expand(u"Due $$yyyy-MM-dd$$."_s, thursdayMorning());

  QCOMPARE(text, u"Due 2026-03-05."_s);
}

void tst_SnippetStore::uuidIsNewForEachInsert() {
  const QString first = SnippetStore::expand(u"$uuid$"_s, thursdayMorning());
  const QString second = SnippetStore::expand(u"$uuid$"_s, thursdayMorning());

  QVERIFY(!QUuid::fromString(first).isNull());
  QVERIFY(!QUuid::fromString(second).isNull());
  QCOMPARE_NE(first, second);
}

QTEST_GUILESS_MAIN(tst_SnippetStore)
#include "tst_snippetstore.moc"
