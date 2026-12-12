#include "triggerdetector.h"

#include <QObject>
#include <QTest>

#include <optional>

using namespace Qt::StringLiterals;

class tst_TriggerDetector : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void pastedBracketsOpenNoPicker();
};

void tst_TriggerDetector::init() { QTest::failOnWarning(); }

void tst_TriggerDetector::pastedBracketsOpenNoPicker() {
  const std::optional<Trigger> pasted =
      TriggerDetector::triggerOf(u"See [[", 2);
  const std::optional<Trigger> typed = TriggerDetector::triggerOf(u"See [[", 1);

  QVERIFY(!pasted);
  QCOMPARE(typed, Trigger::NoteLink);
}

QTEST_GUILESS_MAIN(tst_TriggerDetector)
#include "tst_triggerdetector.moc"
