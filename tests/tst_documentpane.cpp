#include "appdata.h"
#include "appwindow.h"
#include "fakeformat.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QDesktopServices>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>

using namespace Qt::StringLiterals;

// Takes the URLs that the app opens outside.
class UrlCatcher : public QObject {
  Q_OBJECT

public:
  [[nodiscard]] const QList<QUrl> &urls() const { return m_urls; }

public Q_SLOTS:
  void open(const QUrl &url) { m_urls.append(url); }

private:
  QList<QUrl> m_urls;
};

namespace {

// The window of `app` at 1000 px, with the right panel as a drawer.
QQuickWindow *loadWindow(App &app) {
  QQuickWindow *window = app.load({1000, 720});
  if (window == nullptr || !QTest::qWaitForWindowExposed(window) ||
      !QTest::qWaitFor(
          [&app] { return !app.workspace().repositoryId().isEmpty(); })) {
    return nullptr;
  }
  return window;
}

// The item `name` of `window` once it shows, or null.
QQuickItem *shown(const QQuickWindow *window, const QString &name) {
  QQuickItem *item = nullptr;
  const bool found = QTest::qWaitFor([window, &name, &item] {
    item = window->findChild<QQuickItem *>(name);
    return item != nullptr && item->isVisible();
  });
  return found ? item : nullptr;
}

} // namespace

class tst_DocumentPane : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void formatShowsOnlyItsOwnActions();
  void actionOfTheMenuHasNoButton();
  void textTypedBeforeASwitchOfFormatIsSaved();
  void formatWithNoViewOpensInTheSystemApp();
  void fileWithNoViewKeepsTheOpenNote();
  void viewThatFailsToLoadShowsTheFile();
  void tabStaysAcrossASwitchOfFormat();
};

void tst_DocumentPane::initTestCase() { QQuickStyle::setStyle(u"QtUiLib"_s); }

void tst_DocumentPane::init() { failOnUnexpectedWarnings(); }

void tst_DocumentPane::formatShowsOnlyItsOwnActions() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  QVERIFY(data.put(*repository, u"a.fake"_s, "fake"));
  App app(data, QUrl(u"http://127.0.0.1:1"_s), addFakeFormats);
  QVERIFY2(app.formatError().isEmpty(), qPrintable(app.formatError()));
  QQuickWindow *window = loadWindow(app);
  QVERIFY(window);
  app.workspace().setDocumentPath(u"note.md"_s);
  const QPointer<QQuickItem> edit = shown(window, u"editButton"_s);
  // The tab is in the closed drawer.
  QTRY_VERIFY(window->findChild<QQuickItem *>(u"outlineTab"_s));
  const QPointer<QQuickItem> outline =
      window->findChild<QQuickItem *>(u"outlineTab"_s);
  QVERIFY(edit);
  QVERIFY(outline);
  QVERIFY(shown(window, u"rightPanelButton"_s));

  app.workspace().setDocumentPath(u"a.fake"_s);

  QVERIFY(shown(window, u"fakeButton"_s));
  QTRY_VERIFY(edit.isNull());
  QTRY_VERIFY(outline.isNull());
  auto *rightPanelButton =
      window->findChild<QQuickItem *>(u"rightPanelButton"_s);
  QVERIFY(rightPanelButton);
  QVERIFY(!rightPanelButton->isVisible());
}

void tst_DocumentPane::actionOfTheMenuHasNoButton() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.fake"_s, "fake"));
  App app(data, QUrl(u"http://127.0.0.1:1"_s), addFakeFormats);
  QVERIFY2(app.formatError().isEmpty(), qPrintable(app.formatError()));
  QQuickWindow *window = loadWindow(app);
  QVERIFY(window);
  app.workspace().setDocumentPath(u"a.fake"_s);
  QQuickItem *menuButton = shown(window, u"noteMenuButton"_s);
  QVERIFY(menuButton);
  QVERIFY(shown(window, u"fakeButton"_s));

  click(window, menuButton);

  QVERIFY(shown(window, u"fakeMenuActionMenuItem"_s));
  const auto *button = window->findChild<QQuickItem *>(u"fakeMenuAction"_s);
  QVERIFY(button == nullptr || !button->isVisible());
}

void tst_DocumentPane::textTypedBeforeASwitchOfFormatIsSaved() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  QVERIFY(data.put(*repository, u"a.fake"_s, "start"));
  App app(data, QUrl(u"http://127.0.0.1:1"_s), addFakeFormats);
  QVERIFY2(app.formatError().isEmpty(), qPrintable(app.formatError()));
  QQuickWindow *window = loadWindow(app);
  QVERIFY(window);
  app.workspace().setDocumentPath(u"a.fake"_s);
  const QPointer<QQuickItem> field = shown(window, u"fakeText"_s);
  QVERIFY(field);
  QTRY_COMPARE(field->property("text").toString(), u"start"_s);
  field->setProperty("text", u"one"_s);

  app.workspace().setDocumentPath(u"note.md"_s);
  // Between aboutToChangeDocument and documentChanged.
  QVERIFY(field);
  field->setProperty("text", u"one two"_s);

  QTRY_COMPARE(app.workspace().documentPath(), u"note.md"_s);
  QTRY_COMPARE(contentOf(data.filePath(*repository, u"a.fake"_s)),
               "one two"_ba);
}

void tst_DocumentPane::formatWithNoViewOpensInTheSystemApp() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"b.noview"_s, "plain"));
  App app(data, QUrl(u"http://127.0.0.1:1"_s), addFakeFormats);
  QVERIFY2(app.formatError().isEmpty(), qPrintable(app.formatError()));
  QQuickWindow *window = loadWindow(app);
  QVERIFY(window);
  UrlCatcher catcher;
  QDesktopServices::setUrlHandler(u"file"_s, &catcher, "open");
  const auto unset =
      qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"file"_s); });

  app.workspace().setDocumentPath(u"b.noview"_s);

  QTRY_COMPARE(catcher.urls().size(), 1);
  QCOMPARE(catcher.urls().constFirst(), app.workspace().fileUrl(u"b.noview"_s));
}

void tst_DocumentPane::fileWithNoViewKeepsTheOpenNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  QVERIFY(data.put(*repository, u"b.noview"_s, "plain"));
  App app(data, QUrl(u"http://127.0.0.1:1"_s), addFakeFormats);
  QVERIFY2(app.formatError().isEmpty(), qPrintable(app.formatError()));
  QQuickWindow *window = loadWindow(app);
  QVERIFY(window);
  Workspace &workspace = app.workspace();
  workspace.setDocumentPath(u"note.md"_s);
  QTRY_COMPARE(workspace.documentPath(), u"note.md"_s);
  UrlCatcher catcher;
  QDesktopServices::setUrlHandler(u"file"_s, &catcher, "open");
  const auto unset =
      qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"file"_s); });
  const QSignalSpy leaves(&workspace, &Workspace::aboutToChangeDocument);
  const QSignalSpy changes(&workspace, &Workspace::documentChanged);

  workspace.setDocumentPath(u"b.noview"_s);

  QTRY_COMPARE(catcher.urls().size(), 1);
  const auto recent = workspace.recentNotes(5);
  QTRY_VERIFY(recent.isFinished());
  QVERIFY(recent.result());
  QCOMPARE(recent.result()->size(), 1);
  QCOMPARE(recent.result()->constFirst().path, u"note.md"_s);
  QCOMPARE(workspace.documentPath(), u"note.md"_s);
  QCOMPARE(leaves.count(), 0);
  QCOMPARE(changes.count(), 0);
}

void tst_DocumentPane::viewThatFailsToLoadShowsTheFile() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.fake"_s, "fake"));
  QVERIFY(data.put(*repository, u"c.broken"_s, "broken"));
  App app(data, QUrl(u"http://127.0.0.1:1"_s), addFakeFormats);
  QVERIFY2(app.formatError().isEmpty(), qPrintable(app.formatError()));
  QQuickWindow *window = loadWindow(app);
  QVERIFY(window);
  app.workspace().setDocumentPath(u"a.fake"_s);
  const QPointer<QQuickItem> fakeView = shown(window, u"fakeView"_s);
  QVERIFY(fakeView);
  QTest::ignoreMessage(QtWarningMsg,
                       QRegularExpression(u"MissingView\\.qml"_s));

  app.workspace().setDocumentPath(u"c.broken"_s);

  QTRY_VERIFY(fakeView.isNull());
  QQuickItem *error = shown(window, u"viewError"_s);
  QVERIFY(error);
  QCOMPARE(error->property("text").toString(), u"c"_s);
}

void tst_DocumentPane::tabStaysAcrossASwitchOfFormat() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  QVERIFY(data.put(*repository, u"a.fake"_s, "fake"));
  App app(data, QUrl(u"http://127.0.0.1:1"_s), addFakeFormats);
  QVERIFY2(app.formatError().isEmpty(), qPrintable(app.formatError()));
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setDocumentPath(u"note.md"_s);
  QQuickItem *tagsTab = shown(window, u"tagsTab"_s);
  QVERIFY(tagsTab);
  auto *tabs = window->findChild<QQuickItem *>(u"rightPanelTabs"_s);
  QVERIFY(tabs);
  click(window, tagsTab);
  QTRY_COMPARE(tabs->property("currentIndex").toInt(), 2);
  app.workspace().setDocumentPath(u"a.fake"_s);
  QVERIFY(shown(window, u"fakeView"_s));
  QTRY_VERIFY(!window->findChild<QQuickItem *>(u"tagsTab"_s));

  app.workspace().setDocumentPath(u"note.md"_s);

  QVERIFY(shown(window, u"tagsTab"_s));
  QCOMPARE(tabs->property("currentItem").value<QQuickItem *>(),
           window->findChild<QQuickItem *>(u"tagsTab"_s));
}

QTEST_MAIN(tst_DocumentPane)
#include "tst_documentpane.moc"
