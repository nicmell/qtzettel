#include "appconfiguration.h"
#include "appdata.h"
#include "notelistmodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QDateTime>
#include <QDir>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QList>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QStyleHints>
#include <QTest>
#include <QVariant>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// The objects of the main window, on a data folder of the test.
class App {
public:
  explicit App(const AppData &data)
      : m_workspace(data.path(), thursdayMorning),
        m_configuration(data.configurationPath()) {}

  Workspace &workspace() { return m_workspace; }
  AppConfiguration &configuration() { return m_configuration; }

  QQuickWindow *load(QSize size) {
    m_engine.setInitialProperties(
        {{u"width"_s, size.width()},
         {u"height"_s, size.height()},
         {u"workspace"_s, QVariant::fromValue(&m_workspace)},
         {u"configuration"_s, QVariant::fromValue(&m_configuration)}});
    m_engine.loadFromModule(u"QtZettel"_s, u"Main"_s);
    if (m_engine.rootObjects().size() != 1) {
      return nullptr;
    }
    return qobject_cast<QQuickWindow *>(m_engine.rootObjects().constFirst());
  }

private:
  Workspace m_workspace;
  AppConfiguration m_configuration;
  // The window goes before the objects that it shows.
  QQmlApplicationEngine m_engine;
};

QRectF sceneRect(const QQuickItem *item) {
  return item->mapRectToScene(item->boundingRect());
}

void click(QQuickWindow *window, const QQuickItem *item) {
  QTest::mouseClick(window, Qt::LeftButton, {},
                    item->mapToScene(item->boundingRect().center()).toPoint());
}

QQuickItem *rowAt(QQuickItem *list, int index) {
  QQuickItem *row = nullptr;
  QMetaObject::invokeMethod(list, "itemAtIndex",
                            Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, index));
  return row;
}

// The visible items of `root` and below it.
QList<QQuickItem *> visibleTree(QQuickItem *root) {
  QList<QQuickItem *> items{root};
  for (qsizetype next = 0; next < items.size(); ++next) {
    const QList<QQuickItem *> children = items.at(next)->childItems();
    for (QQuickItem *child : children) {
      if (child->isVisible()) {
        items.append(child);
      }
    }
  }
  return items;
}

// The texts of the parts of the breadcrumb, from the root.
QStringList breadcrumbTexts(QQuickItem *breadcrumb) {
  QList<QQuickItem *> parts = visibleTree(breadcrumb);
  parts.removeIf([](const QQuickItem *item) {
    return item->objectName() != u"breadcrumbPart"_s;
  });
  std::ranges::sort(parts, {},
                    [](const QQuickItem *part) { return sceneRect(part).x(); });
  QStringList texts;
  texts.reserve(parts.size());
  for (const QQuickItem *part : std::as_const(parts)) {
    texts.append(part->property("text").toString());
  }
  return texts;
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
  void rowTextFollowsItsItem();
  void breadcrumbFollowsTheFolder();
  void listAt390HasNoHorizontalOverflow();
  void secondTapOnASelectedNoteDeselectsIt();
  void saveShots_data();
  void saveShots();
};

void tst_App::initTestCase() { QQuickStyle::setStyle(u"QtUiLib"_s); }

void tst_App::init() { QTest::failOnWarning(); }

void tst_App::mainWindowLoadsWithoutWarnings() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QVERIFY(app.load({1100, 720}));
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
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *notesList = window->findChild<QQuickItem *>(u"notesList"_s);
  auto *notePane = window->findChild<QQuickItem *>(u"notePane"_s);
  QVERIFY(notesList);
  QVERIFY(notePane);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setNotePath(u"note.md"_s);
  QTRY_COMPARE(app.workspace().notePath(), u"note.md"_s);

  window->resize(390, 844);
  QTRY_COMPARE(sceneRect(notePane).width(), 390.0);
  QVERIFY(notePane->isVisible());
  QVERIFY(!notesList->isVisible());
  QCOMPARE(app.workspace().notePath(), u"note.md"_s);
}

void tst_App::sidebarIsADrawerUnder900() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({390, 844});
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
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *menuButton = window->findChild<QQuickItem *>(u"menuButton"_s);
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(menuButton);
  QVERIFY(sidebar);

  click(window, menuButton);
  QTRY_VERIFY(sidebar->isVisible());
  QTRY_COMPARE(sceneRect(sidebar).left(), 0.0);
}

void tst_App::rightPanelIsAColumnFrom1200() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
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
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load(size);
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
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({width, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  auto *popup = window->findChild<QObject *>(drawer);
  QVERIFY(shell);
  QVERIFY(popup);
  QVERIFY(shell->setProperty(flag.constData(), true));
  QTRY_VERIFY(popup->property("opened").toBool());

  window->resize(1280, 800);
  QTRY_VERIFY(!popup->property("visible").toBool());
  QVERIFY(!shell->property(flag.constData()).toBool());
}

void tst_App::noteTitleShowsMarkupAsText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "---\ntitle: <b>x</b>\n---\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *title = window->findChild<QQuickItem *>(u"noteTitle"_s);
  QVERIFY(title);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setNotePath(u"note.md"_s);
  const QString text = u"<b>x</b>"_s;
  QTRY_COMPARE(title->property("text").toString(), text);

  const QFontMetricsF metrics(title->property("font").value<QFont>());
  QCOMPARE(title->property("contentWidth").toReal(),
           metrics.horizontalAdvance(text));
}

void tst_App::rowTextFollowsItsItem() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"2026 plan.md"_s, "# Budget\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  const auto rowTitle = [list] {
    QQuickItem *row = rowAt(list, 0);
    auto *title = row ? row->findChild<QQuickItem *>(u"rowTitle"_s) : nullptr;
    return title ? title->property("text").toString() : QString();
  };
  QCOMPARE(rowTitle(), u"Budget"_s);

  app.configuration().setRowText(AppConfiguration::RowText::FileName);

  QTRY_COMPARE(rowTitle(), u"2026 plan.md"_s);
}

void tst_App::breadcrumbFollowsTheFolder() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Projects/plan.md"_s, "# Plan\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  auto *breadcrumb = window->findChild<QQuickItem *>(u"breadcrumb"_s);
  QVERIFY(list);
  QVERIFY(breadcrumb);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  QCOMPARE(breadcrumbTexts(breadcrumb), QStringList{u"Notes"_s});
  QQuickItem *folderRow = rowAt(list, 0);
  QVERIFY(folderRow);

  click(window, folderRow);

  QTRY_COMPARE(breadcrumbTexts(breadcrumb),
               (QStringList{u"Notes"_s, u"Projects"_s}));
}

void tst_App::listAt390HasNoHorizontalOverflow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QByteArray word(90, 'w');
  QVERIFY(data.put(*repository, QString::fromLatin1(word) + u"/inner.md"_s,
                   "# Inner\n"));
  QVERIFY(data.put(*repository, u"long.md"_s,
                   "# " + word + "\n\n" + word + ' ' + word + '\n'));
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 2);

  for (int index = 0; index < 2; ++index) {
    QQuickItem *row = rowAt(list, index);
    QVERIFY(row);
    const QList<QQuickItem *> items = visibleTree(row);
    for (QQuickItem *item : items) {
      QVERIFY2(sceneRect(item).right() <= 390.0,
               qPrintable(u"%1 of row %2 ends at %3"_s.arg(
                   QString::fromLatin1(item->metaObject()->className()),
                   QString::number(index),
                   QString::number(sceneRect(item).right()))));
    }
  }
}

void tst_App::secondTapOnASelectedNoteDeselectsIt() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  QStyleHints *hints = QGuiApplication::styleHints();
  const int holdInterval = hints->mousePressAndHoldInterval();
  const auto restoreInterval = qScopeGuard([hints, holdInterval] {
    hints->setMousePressAndHoldInterval(holdInterval);
  });
  hints->setMousePressAndHoldInterval(100);
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  auto *notes = list->property("model").value<NoteListModel *>();
  QQuickItem *row = rowAt(list, 0);
  QVERIFY(notes);
  QVERIFY(row);
  const QPoint center = row->mapToScene(row->boundingRect().center()).toPoint();

  QTest::mousePress(window, Qt::LeftButton, {}, center);
  QTRY_COMPARE(notes->selectionCount(), 1);
  QTest::mouseRelease(window, Qt::LeftButton, {}, center);
  QCOMPARE(notes->selectionCount(), 1);
  // Away from the press, so that the click is no double click.
  QTest::mouseClick(window, Qt::LeftButton, {}, center + QPoint(40, 0));

  QTRY_COMPARE(notes->selectionCount(), 0);
  QCOMPARE(app.workspace().notePath(), QString());
}

void tst_App::saveShots_data() {
  QTest::addColumn<QSize>("size");
  QTest::addColumn<QString>("state");
  const QSize wide(1280, 800);
  const QSize phone(390, 844);
  QTest::newRow("1280") << wide << u"note"_s;
  QTest::newRow("1280-new-note") << wide << u"new note"_s;
  QTest::newRow("1280-bin") << wide << u"bin"_s;
  QTest::newRow("390") << phone << u"list"_s;
  QTest::newRow("390-sidebar") << phone << u"sidebar"_s;
  QTest::newRow("390-selection") << phone << u"selection"_s;
  QTest::newRow("390-new-note") << phone << u"new note"_s;
}

// Not a test: with QTZETTEL_SHOTS set to a folder, saves the main window there
// as PNG files, to compare it with the mockups.
void tst_App::saveShots() {
  QFETCH(QSize, size);
  QFETCH(QString, state);
  const QString folder = qEnvironmentVariable("QTZETTEL_SHOTS");
  if (folder.isEmpty()) {
    QSKIP("QTZETTEL_SHOTS names no folder");
  }
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QDateTime start = thursdayMorning();
  QVERIFY(data.put(*repository, u"Projects/plan.md"_s, "# Plan\n"));
  QVERIFY(data.put(*repository, u"Journal/today.md"_s, "# Today\n"));
  QVERIFY(data.put(*repository, u"budget.md"_s,
                   "---\npin: true\ntags: [money]\n---\n# Budget 2026\n\n"
                   "Rent, food and the trip to Lisbon in May.\n",
                   start));
  QVERIFY(data.put(*repository, u"reading.md"_s,
                   "# Reading list\n\nThe books of this year, with a line "
                   "about each one. #books\n",
                   start.addDays(-3)));
  QVERIFY(data.put(*repository, u"ideas.md"_s,
                   "# Ideas\n\nA garden in the yard, and a shelf for the "
                   "hall.\n",
                   start.addDays(-9)));
  App app(data);
  QQuickWindow *window = app.load(size);
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 5);
  auto *notes = list->property("model").value<NoteListModel *>();
  QVERIFY(notes);

  if (state == u"note"_s) {
    app.workspace().setNotePath(u"budget.md"_s);
    QTRY_COMPARE(app.workspace().notePath(), u"budget.md"_s);
  } else if (state == u"sidebar"_s) {
    auto *shell = window->findChild<QObject *>(u"shell"_s);
    auto *drawer = window->findChild<QObject *>(u"sidebarDrawer"_s);
    QVERIFY(shell);
    QVERIFY(drawer);
    QVERIFY(shell->setProperty("sidebarOpen", true));
    QTRY_VERIFY(drawer->property("opened").toBool());
  } else if (state == u"selection"_s) {
    notes->toggleSelected(2);
    notes->toggleSelected(3);
  } else if (state == u"new note"_s) {
    auto *dialog = window->findChild<QQuickItem *>(u"newNoteDialog"_s);
    QVERIFY(dialog);
    QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
    QTRY_VERIFY(dialog->property("opened").toBool());
    for (const char key : {'T', 'r', 'i', 'p', '?'}) {
      QTest::keyClick(window, key);
    }
  } else if (state == u"bin"_s) {
    notes->moveToBin({u"ideas.md"_s, u"Journal"_s});
    QTRY_COMPARE(list->property("count").toInt(), 3);
    auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
    QVERIFY(sidebar);
    QVERIFY(QMetaObject::invokeMethod(sidebar, "binRequested"));
    QTRY_VERIFY(window->findChild<QQuickItem *>(u"binItems"_s));
    auto *items = window->findChild<QQuickItem *>(u"binItems"_s);
    QTRY_COMPARE(items->property("count").toInt(), 2);
  }
  // Transitions of popups and pages end.
  QTest::qWait(500);

  const QImage image = window->grabWindow();
  QVERIFY(!image.isNull());
  QVERIFY(image.save(QDir(folder).filePath(
      u"main-%1.png"_s.arg(QString::fromLatin1(QTest::currentDataTag())))));
}

QTEST_MAIN(tst_App)
#include "tst_app.moc"
