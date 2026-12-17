#include "appdata.h"
#include "appwindow.h"
#include "csvsession.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QByteArray>
#include <QFont>
#include <QFontMetricsF>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QString>
#include <QTest>
#include <QVariant>

#include <algorithm>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

// The window of `app` at 1280 × 800, with the table of `path` in the grid.
QQuickWindow *openTable(App &app, const QString &path) {
  QQuickWindow *window = app.load({1280, 800});
  if (window == nullptr || !QTest::qWaitForWindowExposed(window) ||
      !QTest::qWaitFor(
          [&app] { return !app.workspace().repositoryId().isEmpty(); })) {
    return nullptr;
  }
  app.workspace().setDocumentPath(path);
  const bool shown = QTest::qWaitFor([window, &path] {
    const auto *grid = window->findChild<QQuickItem *>(u"csvGrid"_s);
    const auto *session = window->findChild<CsvSession *>();
    return grid != nullptr && grid->isVisible() && session != nullptr &&
           session->path() == path;
  });
  return shown ? window : nullptr;
}

// The visible item `name` at or below `root`.
QQuickItem *shownItem(QQuickItem *root, const QString &name) {
  const QList<QQuickItem *> items = visibleTree(root);
  const auto found =
      std::ranges::find_if(items, [&name](const QQuickItem *item) {
        return item->objectName() == name;
      });
  return found == items.end() ? nullptr : *found;
}

// The delegate `name` of the grid at `row` and `column`, once it shows.
QQuickItem *delegateAt(const QQuickWindow *window, const QString &name, int row,
                       int column) {
  QQuickItem *found = nullptr;
  std::ignore = QTest::qWaitFor([window, &name, row, column, &found] {
    const QList<QQuickItem *> items = visibleTree(window->contentItem());
    for (QQuickItem *item : items) {
      if (item->objectName() == name && item->property("row").toInt() == row &&
          item->property("column").toInt() == column) {
        found = item;
        return true;
      }
    }
    return false;
  });
  return found;
}

// True when `text` shows its text with no markup: as wide as its plain text.
bool showsPlainText(const QQuickItem *text) {
  const QFontMetricsF metrics(text->property("font").value<QFont>());
  const qreal plainWidth =
      metrics.horizontalAdvance(text->property("text").toString());
  return text->property("contentWidth").toReal() >= plainWidth * 0.9;
}

} // namespace

class tst_CsvView : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void escapeDropsTheText();
  void valueWithMarkupShowsAsText();
};

void tst_CsvView::initTestCase() { QQuickStyle::setStyle(u"QtUiLib"_s); }

void tst_CsvView::init() { failOnUnexpectedWarnings(); }

void tst_CsvView::escapeDropsTheText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"table.csv"_s, "a,b\n1,2\n"));
  App app(data);
  QQuickWindow *window = openTable(app, u"table.csv"_s);
  QVERIFY(window);
  const QQuickItem *cell = delegateAt(window, u"csvCell"_s, 0, 0);
  QVERIFY(cell);
  click(window, cell);
  QTest::keyClick(window, Qt::Key_X);
  const QPointer editor = delegateAt(window, u"csvCellEditor"_s, 0, 0);
  QVERIFY(editor);
  QCOMPARE(editor->property("text").toString(), u"x"_s);

  QTest::keyClick(window, Qt::Key_Escape);

  QTRY_VERIFY(editor.isNull() || !editor->isVisible());
  const auto *session = window->findChild<CsvSession *>();
  QVERIFY(session);
  QVERIFY(!session->isCellOpen());
  app.workspace().leaveDocument();
  app.workspace().setDocumentPath({});
  QTRY_VERIFY(app.workspace().documentPath().isEmpty());
  QCOMPARE(contentOf(data.filePath(*repository, u"table.csv"_s)),
           "a,b\n1,2\n"_ba);
}

void tst_CsvView::valueWithMarkupShowsAsText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(
      data.put(*repository, u"table.csv"_s, "<b>title</b>,y\n<b>x</b>,2\n"));
  App app(data);
  QQuickWindow *window = openTable(app, u"table.csv"_s);
  QVERIFY(window);

  QQuickItem *cell = delegateAt(window, u"csvCell"_s, 0, 0);
  QQuickItem *title = delegateAt(window, u"csvTitle"_s, 0, 0);

  QVERIFY(cell);
  QVERIFY(title);
  const QQuickItem *cellText = shownItem(cell, u"csvCellText"_s);
  const QQuickItem *titleText = shownItem(title, u"csvTitleText"_s);
  QVERIFY(cellText);
  QVERIFY(titleText);
  QCOMPARE(cellText->property("text").toString(), u"<b>x</b>"_s);
  QCOMPARE(titleText->property("text").toString(), u"<b>title</b>"_s);
  QVERIFY(showsPlainText(cellText));
  QVERIFY(showsPlainText(titleText));
}

QTEST_MAIN(tst_CsvView)
#include "tst_csvview.moc"
