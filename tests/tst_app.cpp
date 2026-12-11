#include <QFont>
#include <QFontMetricsF>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

QQuickWindow *loadMainWindow(QQmlApplicationEngine &engine, QSize size) {
  engine.setInitialProperties(
      {{u"width"_s, size.width()}, {u"height"_s, size.height()}});
  engine.loadFromModule(u"QtZettel"_s, u"Main"_s);
  if (engine.rootObjects().size() != 1) {
    return nullptr;
  }
  return qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
}

QRectF sceneRect(const QQuickItem *item) {
  return item->mapRectToScene(item->boundingRect());
}

} // namespace

class tst_App : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void mainWindowLoadsWithoutWarnings();
  void storageKitImportsAtRunTime();
  void noteStaysOpenWhenTheWindowGetsNarrow();
  void sidebarIsADrawerUnder900();
  void menuButtonOpensTheSidebar();
  void rightPanelIsAColumnFrom1200();
  void toolBarsOfThePanesLineUp_data();
  void toolBarsOfThePanesLineUp();
  void drawerClosesWhenItsPanelBecomesAColumn_data();
  void drawerClosesWhenItsPanelBecomesAColumn();
  void noteTitleShowsMarkupAsText();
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

void tst_App::noteStaysOpenWhenTheWindowGetsNarrow() {
  QQmlApplicationEngine engine;
  QQuickWindow *window = loadMainWindow(engine, {1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  auto *notesList = window->findChild<QQuickItem *>(u"notesList"_s);
  auto *notePane = window->findChild<QQuickItem *>(u"notePane"_s);
  QVERIFY(shell);
  QVERIFY(notesList);
  QVERIFY(notePane);
  QVERIFY(shell->setProperty("notePath", u"note.md"_s));

  window->resize(390, 844);
  QVERIFY(QTest::qWaitFor([notePane] {
    return qFuzzyCompare(sceneRect(notePane).width(), 390.0);
  }));
  QVERIFY(notePane->isVisible());
  QVERIFY(!notesList->isVisible());
  QCOMPARE(shell->property("notePath").toString(), u"note.md"_s);
}

void tst_App::sidebarIsADrawerUnder900() {
  QQmlApplicationEngine engine;
  QQuickWindow *window = loadMainWindow(engine, {390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  auto *notesList = window->findChild<QQuickItem *>(u"notesList"_s);
  QVERIFY(sidebar);
  QVERIFY(notesList);

  QVERIFY(!sidebar->isVisible());
  QCOMPARE(sceneRect(notesList).left(), 0.0);
  QCOMPARE(sceneRect(notesList).width(), 390.0);
}

void tst_App::menuButtonOpensTheSidebar() {
  QQmlApplicationEngine engine;
  QQuickWindow *window = loadMainWindow(engine, {390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *menuButton = window->findChild<QQuickItem *>(u"menuButton"_s);
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(menuButton);
  QVERIFY(sidebar);

  QTest::mouseClick(
      window, Qt::LeftButton, {},
      menuButton->mapToScene(menuButton->boundingRect().center()).toPoint());
  QVERIFY(QTest::qWaitFor([sidebar] { return sidebar->isVisible(); }));
  QVERIFY(QTest::qWaitFor(
      [sidebar] { return qFuzzyIsNull(sceneRect(sidebar).left()); }));
}

void tst_App::rightPanelIsAColumnFrom1200() {
  QQmlApplicationEngine engine;
  QQuickWindow *window = loadMainWindow(engine, {1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *rightPanel = window->findChild<QQuickItem *>(u"rightPanel"_s);
  auto *notePane = window->findChild<QQuickItem *>(u"notePane"_s);
  QVERIFY(rightPanel);
  QVERIFY(notePane);

  QVERIFY(rightPanel->isVisible());
  const QRectF panel = sceneRect(rightPanel);
  QCOMPARE(panel.right(), 1280.0);
  QCOMPARE_LE(sceneRect(notePane).right(), panel.left());
}

void tst_App::toolBarsOfThePanesLineUp_data() {
  QTest::addColumn<QSize>("size");
  QTest::newRow("menu button shown") << QSize(800, 600);
  QTest::newRow("both buttons hidden") << QSize(1280, 800);
}

void tst_App::toolBarsOfThePanesLineUp() {
  QFETCH(QSize, size);
  QQmlApplicationEngine engine;
  QQuickWindow *window = loadMainWindow(engine, size);
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *notesList = window->findChild<QQuickItem *>(u"notesList"_s);
  auto *notePane = window->findChild<QQuickItem *>(u"notePane"_s);
  QVERIFY(notesList);
  QVERIFY(notePane);
  auto *listBar = notesList->property("header").value<QQuickItem *>();
  auto *noteBar = notePane->property("header").value<QQuickItem *>();
  QVERIFY(listBar);
  QVERIFY(noteBar);

  QCOMPARE(listBar->height(), noteBar->height());
}

void tst_App::drawerClosesWhenItsPanelBecomesAColumn_data() {
  QTest::addColumn<int>("width");
  QTest::addColumn<QByteArray>("flag");
  QTest::addColumn<QString>("drawer");
  QTest::newRow("sidebar") << 800 << "sidebarOpen"_ba << u"sidebarDrawer"_s;
  QTest::newRow("right panel")
      << 1100 << "rightPanelOpen"_ba << u"rightDrawer"_s;
}

void tst_App::drawerClosesWhenItsPanelBecomesAColumn() {
  QFETCH(int, width);
  QFETCH(QByteArray, flag);
  QFETCH(QString, drawer);
  QQmlApplicationEngine engine;
  QQuickWindow *window = loadMainWindow(engine, {width, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  auto *popup = window->findChild<QObject *>(drawer);
  QVERIFY(shell);
  QVERIFY(popup);
  QVERIFY(shell->setProperty(flag.constData(), true));
  QVERIFY(
      QTest::qWaitFor([popup] { return popup->property("opened").toBool(); }));

  window->resize(1280, 800);
  QVERIFY(QTest::qWaitFor(
      [popup] { return !popup->property("visible").toBool(); }));
  QVERIFY(!shell->property(flag.constData()).toBool());
}

void tst_App::noteTitleShowsMarkupAsText() {
  QQmlApplicationEngine engine;
  QQuickWindow *window = loadMainWindow(engine, {1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  auto *title = window->findChild<QQuickItem *>(u"noteTitle"_s);
  QVERIFY(shell);
  QVERIFY(title);
  const QString name = u"<b>x</b>.md"_s;
  QVERIFY(shell->setProperty("notePath", name));

  const QFontMetricsF metrics(title->property("font").value<QFont>());
  QCOMPARE(title->property("contentWidth").toReal(),
           metrics.horizontalAdvance(name));
}

QTEST_MAIN(tst_App)
#include "tst_app.moc"
