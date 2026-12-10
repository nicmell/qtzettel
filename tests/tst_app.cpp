#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>

using namespace Qt::StringLiterals;

class tst_App : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void mainWindowLoadsWithoutWarnings();
  void storageKitImportsAtRunTime();
};

void tst_App::initTestCase() { QQuickStyle::setStyle(u"QtUiLib"_s); }

void tst_App::init() { QTest::failOnWarning(); }

void tst_App::mainWindowLoadsWithoutWarnings() {
  QQmlApplicationEngine engine;
  engine.loadFromModule(u"QtZettel"_s, u"Main"_s);
  QCOMPARE(engine.rootObjects().size(), qsizetype{1});
  QVERIFY(qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()));
}

void tst_App::storageKitImportsAtRunTime() {
  QQmlEngine engine;
  QQmlComponent component(&engine);
  component.setData(
      "import QtQml\nimport StorageKit\nQtObject { property var storage: Storage }"_ba,
      QUrl());
  QVERIFY2(component.isReady(), qPrintable(component.errorString()));
}

QTEST_MAIN(tst_App)
#include "tst_app.moc"
