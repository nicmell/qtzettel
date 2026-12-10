#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTest>

using namespace Qt::StringLiterals;

class tst_App : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void mainWindowLoadsWithoutWarnings();
};

void tst_App::init() { QTest::failOnWarning(); }

void tst_App::mainWindowLoadsWithoutWarnings() {
  QQmlApplicationEngine engine;
  engine.loadFromModule(u"QtZettel"_s, u"Main"_s);
  QCOMPARE(engine.rootObjects().size(), qsizetype{1});
  QVERIFY(qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()));
}

QTEST_MAIN(tst_App)
#include "tst_app.moc"
