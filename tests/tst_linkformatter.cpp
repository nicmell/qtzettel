#include "linkformatter.h"

#include <QObject>
#include <QTest>

using namespace Qt::StringLiterals;

class tst_LinkFormatter : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void spaceInAPathBecomesPercent20();
  void rootOptionGivesAPathFromTheRoot();
};

void tst_LinkFormatter::init() { QTest::failOnWarning(); }

void tst_LinkFormatter::spaceInAPathBecomesPercent20() {
  const QString link =
      LinkFormatter::noteLink({.path = u"My note.md"_s, .title = u"Mine"_s},
                              u"today.md"_s, LinkFormat::Markdown, false);

  QCOMPARE(link, u"[Mine](My%20note.md)"_s);
}

void tst_LinkFormatter::rootOptionGivesAPathFromTheRoot() {
  const QString link = LinkFormatter::noteLink(
      {.path = u"Projects/plan.md"_s, .title = u"Plan"_s},
      u"Journal/today.md"_s, LinkFormat::Markdown, true);

  QCOMPARE(link, u"[Plan](/Projects/plan.md)"_s);
}

QTEST_GUILESS_MAIN(tst_LinkFormatter)
#include "tst_linkformatter.moc"
