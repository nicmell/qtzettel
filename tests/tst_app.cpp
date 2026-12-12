#include "appconfiguration.h"
#include "appdata.h"
#include "notelistmodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QPdfWriter>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>
#include <QUrl>
#include <QUuid>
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

// The visible items of `root` and below it, without the content of an item
// that clips it.
QList<QQuickItem *> unclippedTree(QQuickItem *root) {
  QList<QQuickItem *> items{root};
  for (qsizetype next = 0; next < items.size(); ++next) {
    if (items.at(next)->clip() && next > 0) {
      continue;
    }
    const QList<QQuickItem *> children = items.at(next)->childItems();
    for (QQuickItem *child : children) {
      if (child->isVisible()) {
        items.append(child);
      }
    }
  }
  return items;
}

// The view of the viewer, after `app` opens the note at `path`.
QQuickItem *viewOfNote(App &app, const QQuickWindow *window,
                       const QString &path) {
  if (!QTest::qWaitFor(
          [&app] { return !app.workspace().repositoryId().isEmpty(); })) {
    return nullptr;
  }
  app.workspace().setNotePath(path);
  if (!QTest::qWaitFor(
          [&app, &path] { return app.workspace().notePath() == path; })) {
    return nullptr;
  }
  return window->findChild<QQuickItem *>(u"markdownView"_s);
}

// The row of the viewer `view` at the top of its area.
int topRow(QQuickItem *view) {
  int row = -1;
  QMetaObject::invokeMethod(
      view, "indexAt", Q_RETURN_ARG(int, row), Q_ARG(qreal, 1.0),
      Q_ARG(qreal, view->property("contentY").toReal() +
                       view->property("topMargin").toReal() + 1.0));
  return row;
}

// The text of a note of `count` paragraphs, each with `word` and its number.
QByteArray paragraphs(QByteArrayView word, int count) {
  QByteArray text;
  for (int number = 0; number < count; ++number) {
    text += word;
    text += ' ' + QByteArray::number(number) + "\n\n";
  }
  return text;
}

// The visible items named `name` of `root` and below it, from the top.
QList<QQuickItem *> itemsNamed(QQuickItem *root, const QString &name) {
  QList<QQuickItem *> items = visibleTree(root);
  items.removeIf(
      [&name](const QQuickItem *item) { return item->objectName() != name; });
  std::ranges::sort(items, {},
                    [](const QQuickItem *item) { return sceneRect(item).y(); });
  return items;
}

// The rows of the group `group` of the attributes of the sidebar, as
// "name count".
QStringList attributeRows(QQuickItem *sidebar, const QString &group) {
  QStringList rows;
  const QList<QQuickItem *> items = itemsNamed(sidebar, u"attributeRow"_s);
  for (const QQuickItem *item : items) {
    if (item->property("group").toString() == group) {
      rows.append(item->property("name").toString() + u' ' +
                  item->property("count").toString());
    }
  }
  return rows;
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

// Clicks the first link of the text item `text`.
bool clickLink(QQuickWindow *window, QQuickItem *text) {
  constexpr int step = 4;
  for (int top = step / 2; top < static_cast<int>(text->height());
       top += step) {
    for (int left = step / 2; left < static_cast<int>(text->width());
         left += step) {
      QString link;
      QMetaObject::invokeMethod(text, "linkAt", Q_RETURN_ARG(QString, link),
                                Q_ARG(qreal, left), Q_ARG(qreal, top));
      if (!link.isEmpty()) {
        QTest::mouseClick(window, Qt::LeftButton, {},
                          text->mapToScene(QPointF(left, top)).toPoint());
        return true;
      }
    }
  }
  return false;
}

// Writes the note `Viewer/dialect.md` with each element of the dialect, and
// the image and the PDF file that it shows.
bool writeDialect(const AppData &data, const Repository &repository) {
  QImage picture(240, 120, QImage::Format_ARGB32);
  picture.fill(QColor(u"#3A7BD5"_s));
  if (!data.put(repository, u"Viewer/dialect.md"_s,
                "---\ntags: [demo, viewer]\n---\n# The dialect\n\n[TOC]\n\n"
                "Text with **bold**, *italic*, ~~struck~~, ^raised^, "
                "~lowered~, ==marked==, ||hidden||, `code`, $x^2$, "
                "#3A7BD5, #tag, @author, ${tags}$ and a footnote[^1].\n"
                "Links: [[Plan]], [[Missing note]], [web](https://example.com) "
                "and [heading](#lists).\n\n"
                "## Lists\n\n- one\n  - nested\n- two\n\n1. first\n"
                "2. second\n\n- [ ] open task\n- [x] done task\n\n"
                "> A quote with *style*.\n\n"
                "```cpp\nint main() { return 0; } // a long line of code "
                "that is wider than the column of the viewer\n```\n\n"
                "$$\nE = mc^2\n$$\n\n"
                "| Name | Value | Note |\n|---|---:|:---:|\n"
                "| alpha | 1 | first row of the table |\n"
                "| beta | 22 | second |\n\n"
                "![A blue picture](picture.png)\n\n![A PDF page](page.pdf)\n\n"
                "---\n\n[^1]: The text of the footnote.\n")) {
    return false;
  }
  if (!picture.save(data.filePath(repository, u"Viewer/picture.png"_s))) {
    return false;
  }
  QPdfWriter pdf(data.filePath(repository, u"Viewer/page.pdf"_s));
  QPainter painter(&pdf);
  QFont font = painter.font();
  font.setPointSize(48);
  painter.setFont(font);
  painter.drawText(QRect(0, 0, pdf.width(), pdf.height() / 4), Qt::AlignCenter,
                   u"A page of a PDF file"_s);
  return painter.end();
}

} // namespace

// Takes the URLs that the app asks the system to open.
class UrlCatcher : public QObject {
  Q_OBJECT

public:
  [[nodiscard]] const QList<QUrl> &urls() const { return m_urls; }

public Q_SLOTS:
  void open(const QUrl &url) { m_urls.append(url); }

private:
  QList<QUrl> m_urls;
};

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
  void rightClickOnNewRepositoryCreatesOneAtOnce();
  void tagRowsShowTheirCounts();
  void tapOnAnAttributeValueAsksForASearch();
  void bookmarkedNoteShowsInTheSidebar();
  void firstStartOpensTheIntroductionNote();
  void startOpensTheLastNote();
  void longCodeLineDoesNotWidenThePage();
  void longNoteCreatesOnlyTheVisibleDelegates();
  void negativeImageWidthShowsTheNaturalWidth();
  void openedNoteStartsAtItsTop();
  void linkWithAHeadingScrollsToIt();
  void missingNoteLinkOffersToCreate();
  void imageTapAsksTheSystemToOpenIt();
  void outlineTapScrollsToTheHeading();
  void panelKeepsItsTabAcrossWidthClasses();
  void informationShowsTheCountsOfTheNote();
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

void tst_App::rightClickOnNewRepositoryCreatesOneAtOnce() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_COMPARE(app.workspace().repositories().size(), 1);
  auto *entry = window->findChild<QQuickItem *>(u"repositoriesEntry"_s);
  QVERIFY(entry);
  click(window, entry);
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  QVERIFY(pages);
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());
  auto *button = window->findChild<QQuickItem *>(u"newRepositoryButton"_s);
  QVERIFY(button);

  QTest::mouseClick(
      window, Qt::RightButton, {},
      button->mapToScene(button->boundingRect().center()).toPoint());

  QTRY_COMPARE(app.workspace().repositories().size(), 2);
  QCOMPARE(app.workspace().repositories().constLast().title, u"Notes 2"_s);
  QVERIFY(!window->findChild<QQuickItem *>(u"repositoryForm"_s));
}

void tst_App::tagRowsShowTheirCounts() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\n#idea #draft\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n#idea\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(sidebar);
  QTRY_COMPARE(attributeRows(sidebar, u"Tags"_s),
               (QStringList{u"draft 1"_s, u"idea 2"_s}));

  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n#draft #plan\n"));
  app.workspace().refresh();

  QTRY_COMPARE(attributeRows(sidebar, u"Tags"_s),
               (QStringList{u"draft 2"_s, u"idea 1"_s, u"plan 1"_s}));
}

void tst_App::tapOnAnAttributeValueAsksForASearch() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\n#idea\n"));
  App app(data);
  QSignalSpy searches(&app.workspace(), &Workspace::searchRequested);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(sidebar);
  QTRY_COMPARE(attributeRows(sidebar, u"Tags"_s), QStringList{u"idea 1"_s});

  click(window, itemsNamed(sidebar, u"attributeRow"_s).constFirst());

  QTRY_COMPARE(searches.count(), 1);
  QCOMPARE(searches.constFirst(), (QVariantList{u"tags"_s, u"idea"_s}));
}

void tst_App::bookmarkedNoteShowsInTheSidebar() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Folder/marked.md"_s,
                   "---\nbookmark: true\n---\n# Marked\n"));
  QVERIFY(data.put(*repository, u"plain.md"_s, "# Plain\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(sidebar);

  const auto bookmarks = [sidebar] {
    QStringList titles;
    const QList<QQuickItem *> rows = itemsNamed(sidebar, u"bookmarkRow"_s);
    titles.reserve(rows.size());
    for (const QQuickItem *row : rows) {
      titles.append(row->property("title").toString());
    }
    return titles;
  };
  QTRY_COMPARE(bookmarks(), QStringList{u"Marked"_s});
}

void tst_App::firstStartOpensTheIntroductionNote() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *title = window->findChild<QQuickItem *>(u"noteTitle"_s);
  QVERIFY(title);

  QTRY_COMPARE(app.workspace().notePath(), u"Welcome.md"_s);
  QTRY_COMPARE(title->property("text").toString(), u"Welcome"_s);
}

void tst_App::startOpensTheLastNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"a.md"_s, "# A\n"));
  QVERIFY(data.put(*archive, u"b.md"_s, "# B\n"));
  const QString archiveId = archive->id.toString(QUuid::WithoutBraces);
  {
    Workspace earlier(data.path(), thursdayMorning);
    QTRY_VERIFY(!earlier.repositoryId().isEmpty());
    earlier.setRepositoryId(archiveId);
    QTRY_COMPARE(earlier.repositoryId(), archiveId);
    earlier.setNotePath(u"b.md"_s);
    QTRY_COMPARE(earlier.notePath(), u"b.md"_s);
  }

  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));

  QTRY_COMPARE(app.workspace().repositoryId(), archiveId);
  QTRY_COMPARE(app.workspace().notePath(), u"b.md"_s);
}

void tst_App::longCodeLineDoesNotWidenThePage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"code.md"_s,
                   "```\n" + QByteArray(400, 'x') + "\n```\n\nAfter\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"code.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 2);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *code = row->findChild<QQuickItem *>(u"codeFlickable"_s);
  QVERIFY(code);

  QCOMPARE_GT(code->property("contentWidth").toReal(), code->width());
  QCOMPARE_LE(view->property("contentWidth").toReal(), view->width());
  const qreal right = sceneRect(view).right();
  const QList<QQuickItem *> items = unclippedTree(row);
  for (const QQuickItem *item : items) {
    QVERIFY2(sceneRect(item).right() <= right,
             qPrintable(u"%1 ends at %2"_s.arg(
                 QString::fromLatin1(item->metaObject()->className()),
                 QString::number(sceneRect(item).right()))));
  }
}

void tst_App::longNoteCreatesOnlyTheVisibleDelegates() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"long.md"_s, paragraphs("Paragraph", 5000)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));

  QQuickItem *view = viewOfNote(app, window, u"long.md"_s);

  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 5000);
  auto *content = view->property("contentItem").value<QQuickItem *>();
  QVERIFY(content);
  const QList<QQuickItem *> children = content->childItems();
  const auto rows =
      std::ranges::count(children, u"markdownRow"_s, &QObject::objectName);
  QCOMPARE_GT(rows, 0);
  QCOMPARE_LT(rows, 200);
}

void tst_App::negativeImageWidthShowsTheNaturalWidth() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"image.md"_s,
                   "<img src=\"dot.png\" width=\"-40\">\n"));
  QImage dot(30, 20, QImage::Format_ARGB32);
  dot.fill(Qt::red);
  QVERIFY(dot.save(data.filePath(*repository, u"dot.png"_s)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));

  QQuickItem *view = viewOfNote(app, window, u"image.md"_s);

  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *image = row->findChild<QQuickItem *>(u"noteImage"_s);
  QVERIFY(image);
  QTRY_VERIFY(image->isVisible());
  QCOMPARE(image->width(), 30.0);
}

void tst_App::openedNoteStartsAtItsTop() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, paragraphs("Alpha", 300)));
  QVERIFY(data.put(*repository, u"b.md"_s, paragraphs("Beta", 300)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"a.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 300);
  QVERIFY(view->setProperty("contentY", 4000.0));
  QTRY_COMPARE_GT(topRow(view), 50);

  app.workspace().setNotePath(u"b.md"_s);

  QTRY_COMPARE(app.workspace().notePath(), u"b.md"_s);
  QTRY_COMPARE(topRow(view), 0);
}

void tst_App::linkWithAHeadingScrollsToIt() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"b.md"_s,
                   "# B\n\n" + paragraphs("Filler", 200) + "## Target\n\n" +
                       paragraphs("After", 100)));
  QVERIFY(data.put(*repository, u"a.md"_s, "[[b#Target|Go there]]\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"a.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *text = row->findChild<QQuickItem *>(u"rowText"_s);
  QVERIFY(text);

  QVERIFY(clickLink(window, text));

  QTRY_COMPARE(app.workspace().notePath(), u"b.md"_s);
  QTRY_COMPARE(topRow(view), 201);
}

void tst_App::missingNoteLinkOffersToCreate() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Journal/today.md"_s, "[[Ideas]]\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"Journal/today.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *text = row->findChild<QQuickItem *>(u"rowText"_s);
  QVERIFY(text);

  QVERIFY(clickLink(window, text));

  auto *dialog = window->findChild<QQuickItem *>(u"createNoteDialog"_s);
  QVERIFY(dialog);
  QTRY_VERIFY(dialog->property("opened").toBool());
  QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
  QTRY_COMPARE(app.workspace().notePath(), u"Journal/Ideas.md"_s);
  QVERIFY(QFile::exists(data.filePath(*repository, u"Journal/Ideas.md"_s)));
}

void tst_App::imageTapAsksTheSystemToOpenIt() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"image.md"_s, "![dot](dot.png)\n"));
  QImage dot(30, 20, QImage::Format_ARGB32);
  dot.fill(Qt::red);
  QVERIFY(dot.save(data.filePath(*repository, u"dot.png"_s)));
  UrlCatcher catcher;
  QDesktopServices::setUrlHandler(u"file"_s, &catcher, "open");
  const auto unset =
      qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"file"_s); });
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"image.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *image = row->findChild<QQuickItem *>(u"noteImage"_s);
  QVERIFY(image);
  QTRY_VERIFY(image->isVisible());

  click(window, image);

  QTRY_COMPARE(catcher.urls().size(), 1);
  QCOMPARE(catcher.urls().constFirst(), app.workspace().fileUrl(u"dot.png"_s));
}

void tst_App::outlineTapScrollsToTheHeading() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"long.md"_s,
                   "# Top\n\n" + paragraphs("Filler", 200) + "## Middle\n\n" +
                       paragraphs("After", 100)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"long.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 302);
  auto *outline = window->findChild<QQuickItem *>(u"outlineList"_s);
  QVERIFY(outline);
  QTRY_COMPARE(outline->property("count").toInt(), 2);
  QQuickItem *middle = rowAt(outline, 1);
  QVERIFY(middle);

  click(window, middle);

  QTRY_COMPARE(topRow(view), 201);
}

void tst_App::panelKeepsItsTabAcrossWidthClasses() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *tabs = window->findChild<QQuickItem *>(u"rightPanelTabs"_s);
  auto *tagsTab = window->findChild<QQuickItem *>(u"tagsTab"_s);
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  auto *drawer = window->findChild<QObject *>(u"rightDrawer"_s);
  QVERIFY(tabs);
  QVERIFY(tagsTab);
  QVERIFY(shell);
  QVERIFY(drawer);
  click(window, tagsTab);
  QTRY_COMPARE(tabs->property("currentIndex").toInt(), 2);

  window->resize(800, 800);
  QVERIFY(shell->setProperty("rightPanelOpen", true));

  QTRY_VERIFY(drawer->property("opened").toBool());
  QCOMPARE(tabs->property("currentIndex").toInt(), 2);
}

void tst_App::informationShowsTheCountsOfTheNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s,
                   "---\nid: 20260305\n---\n# A\n\none two three\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\nfour five\n"));
  QVERIFY(data.put(*repository, u"c.md"_s, "[[a]]\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(viewOfNote(app, window, u"a.md"_s));
  auto *button = window->findChild<QQuickItem *>(u"infoButton"_s);
  auto *dialog = window->findChild<QQuickItem *>(u"noteInfoDialog"_s);
  QVERIFY(button);
  QVERIFY(dialog);
  const auto shown = [window](const QString &name) {
    const auto *label = window->findChild<QQuickItem *>(name);
    return label ? label->property("text").toString() : QString();
  };
  click(window, button);
  QTRY_VERIFY(dialog->property("opened").toBool());
  QCOMPARE(shown(u"infoWords"_s), u"4"_s);
  QCOMPARE(shown(u"infoCharacters"_s), u"15"_s);
  QCOMPARE(shown(u"infoNoteId"_s), u"20260305"_s);
  QTRY_COMPARE(shown(u"infoBacklinks"_s), u"1"_s);
  QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
  QTRY_VERIFY(!dialog->property("opened").toBool());

  app.workspace().setNotePath(u"b.md"_s);
  QTRY_COMPARE(app.workspace().notePath(), u"b.md"_s);
  click(window, button);

  QTRY_VERIFY(dialog->property("opened").toBool());
  QCOMPARE(shown(u"infoWords"_s), u"3"_s);
  QCOMPARE(shown(u"infoCharacters"_s), u"11"_s);
  QTRY_COMPARE(shown(u"infoBacklinks"_s), u"0"_s);
}

void tst_App::saveShots_data() {
  QTest::addColumn<QSize>("size");
  QTest::addColumn<QString>("state");
  const QSize wide(1280, 800);
  const QSize phone(390, 844);
  QTest::newRow("1280") << wide << u"note"_s;
  QTest::newRow("1280-new-note") << wide << u"new note"_s;
  QTest::newRow("1280-bin") << wide << u"bin"_s;
  QTest::newRow("1280-repositories") << wide << u"repositories"_s;
  QTest::newRow("1280-settings") << wide << u"settings"_s;
  QTest::newRow("390-repository-form") << phone << u"form"_s;
  QTest::newRow("390") << phone << u"list"_s;
  QTest::newRow("390-sidebar") << phone << u"sidebar"_s;
  QTest::newRow("390-selection") << phone << u"selection"_s;
  QTest::newRow("390-new-note") << phone << u"new note"_s;
  QTest::newRow("1280-viewer") << wide << u"viewer"_s;
  QTest::newRow("390-viewer") << phone << u"viewer"_s;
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
  } else if (state == u"repositories"_s || state == u"form"_s) {
    auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
    QVERIFY(sidebar);
    QVERIFY(QMetaObject::invokeMethod(sidebar, "repositoriesRequested"));
    QTRY_VERIFY(window->findChild<QQuickItem *>(u"repositoriesPage"_s));
    if (state == u"form"_s) {
      auto *page = window->findChild<QQuickItem *>(u"repositoriesPage"_s);
      QVERIFY(QMetaObject::invokeMethod(
          page, "formRequested",
          Q_ARG(QString, app.workspace().repositoryId())));
      QTRY_VERIFY(window->findChild<QQuickItem *>(u"repositoryForm"_s));
    }
  } else if (state == u"settings"_s) {
    auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
    QVERIFY(sidebar);
    QVERIFY(QMetaObject::invokeMethod(sidebar, "settingsRequested"));
    QTRY_VERIFY(window->findChild<QQuickItem *>(u"configurationPage"_s));
  } else if (state == u"viewer"_s) {
    QVERIFY(writeDialect(data, *repository));
    app.workspace().setNotePath(u"Viewer/dialect.md"_s);
    QTRY_COMPARE(app.workspace().notePath(), u"Viewer/dialect.md"_s);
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
