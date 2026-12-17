#include "appdata.h"
#include "appwindow.h"
#include "csvformat.h"
#include "csvsession.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QByteArray>
#include <QFont>
#include <QFontMetricsF>
#include <QFuture>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QUuid>
#include <QVariant>

#include <algorithm>
#include <expected>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

// The window of `app` at `size`, with the table of `path` in the grid.
QQuickWindow *openTable(App &app, const QString &path,
                        QSize size = {1280, 800}) {
  QQuickWindow *window = app.load(size);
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
  void tooltipShowsMarkupAsText();
  void commandsAreInTheMenuAt360();
  void altDownMovesTheRow();
  void informationShowsCountsAndFormat();
  void errorLeavesTheBarActive();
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
  // The save of the leave runs on the worker before this task.
  const QFuture<std::expected<bool, QString>> saved =
      app.workspace().work<bool>(
          QUuid::fromString(app.workspace().repositoryId()),
          [](DocumentWork &) -> std::expected<bool, QString> { return true; });
  QTRY_VERIFY(saved.isFinished());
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

void tst_CsvView::errorLeavesTheBarActive() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  // The detection reads the first 5 records, and the quote of the sixth one is
  // not closed.
  QVERIFY(data.put(*repository, u"table.csv"_s,
                   "a,b\n1,2\n3,4\n5,6\n7,8\n9,\"x\n"));
  App app(data);
  QQuickWindow *window = openTable(app, u"table.csv"_s);
  QVERIFY(window);
  const auto *session = window->findChild<CsvSession *>();
  QVERIFY(session);
  QVERIFY(!session->error().isEmpty());
  QQuickItem *formatButton =
      shownItem(window->contentItem(), u"csvFormatButton"_s);
  QVERIFY(formatButton);
  QVERIFY(formatButton->isEnabled());

  click(window, formatButton);
  QQuickItem *quotes = nullptr;
  QVERIFY(QTest::qWaitFor([window, &quotes] {
    quotes = shownItem(window->contentItem(), u"csvQuotesBox"_s);
    return quotes != nullptr;
  }));
  QVERIFY(quotes->isEnabled());
  int noQuotes = -1;
  QVERIFY(
      QMetaObject::invokeMethod(quotes, "indexOfValue", qReturnArg(noQuotes),
                                QVariant(static_cast<int>(CsvQuotes::None))));
  QVERIFY(noQuotes >= 0);
  QVERIFY(quotes->setProperty("currentIndex", noQuotes));
  QVERIFY(QMetaObject::invokeMethod(quotes, "activated", noQuotes));

  QTRY_VERIFY(session->error().isEmpty());
}

void tst_CsvView::tooltipShowsMarkupAsText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  // 12 empty elements and 20 letters: wider than the widest column, and
  // narrower than the window.
  const QByteArray value =
      QByteArray("<s></s>").repeated(12) + QByteArray(20, 'x');
  QVERIFY(data.put(*repository, u"table.csv"_s, "a,b\n" + value + ",2\n"));
  App app(data);
  QQuickWindow *window = openTable(app, u"table.csv"_s);
  QVERIFY(window);
  const QQuickItem *cell = delegateAt(window, u"csvCell"_s, 0, 0);
  QVERIFY(cell);

  QTest::mouseMove(window,
                   cell->mapToScene(cell->boundingRect().center()).toPoint());

  QQuickItem *tip = nullptr;
  QVERIFY(QTest::qWaitFor([window, &tip] {
    const QList<QQuickItem *> items = visibleTree(window->contentItem());
    const auto found = std::ranges::find_if(items, [](const QQuickItem *item) {
      return item->objectName() != u"csvCellText"_s &&
             item->property("text").toString().startsWith(u"<s></s>");
    });
    tip = found == items.end() ? nullptr : *found;
    return tip != nullptr;
  }));
  QVERIFY(showsPlainText(tip));
}

void tst_CsvView::commandsAreInTheMenuAt360() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"table.csv"_s, "a,b\n1,2\n"));
  App app(data);
  QQuickWindow *window = openTable(app, u"table.csv"_s, {360, 640});
  QVERIFY(window);
  QQuickItem *menuButton =
      shownItem(window->contentItem(), u"noteMenuButton"_s);
  QVERIFY(menuButton);

  click(window, menuButton);

  const QStringList commands{u"csvUndoButton"_s,
                             u"csvRedoButton"_s,
                             u"csvAddRowAboveButton"_s,
                             u"csvAddRowBelowButton"_s,
                             u"csvDeleteRowsButton"_s,
                             u"csvMoveRowsUpButton"_s,
                             u"csvMoveRowsDownButton"_s,
                             u"csvAddColumnLeftButton"_s,
                             u"csvAddColumnRightButton"_s,
                             u"csvDeleteColumnsButton"_s,
                             u"csvMoveColumnsLeftButton"_s,
                             u"csvMoveColumnsRightButton"_s,
                             u"csvRenameColumnButton"_s,
                             u"csvClearButton"_s,
                             u"csvCutButton"_s,
                             u"csvCopyButton"_s,
                             u"csvPasteButton"_s,
                             u"csvSelectAllButton"_s,
                             u"csvConvertButton"_s};
  QVERIFY(QTest::qWaitFor([window] {
    return shownItem(window->contentItem(), u"infoMenuItem"_s) != nullptr;
  }));
  for (const QString &command : commands) {
    QVERIFY2(shownItem(window->contentItem(), command) != nullptr ||
                 shownItem(window->contentItem(), command + u"MenuItem"_s) !=
                     nullptr,
             qPrintable(command));
  }
}

void tst_CsvView::altDownMovesTheRow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"table.csv"_s, "a,b\n1,2\n3,4\n"));
  App app(data);
  QQuickWindow *window = openTable(app, u"table.csv"_s);
  QVERIFY(window);
  const QQuickItem *cell = delegateAt(window, u"csvCell"_s, 0, 0);
  QVERIFY(cell);
  click(window, cell);

  QTest::keyClick(window, Qt::Key_Down, Qt::AltModifier);

  auto *session = window->findChild<CsvSession *>();
  QVERIFY(session);
  QCOMPARE(session->model()->index(1, 0).data().toString(), u"1"_s);
}

void tst_CsvView::informationShowsCountsAndFormat() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"table.csv"_s, "a;b\n1;2\n"));
  App app(data);
  QQuickWindow *window = openTable(app, u"table.csv"_s);
  QVERIFY(window);
  QQuickItem *infoButton = shownItem(window->contentItem(), u"infoButton"_s);
  QVERIFY(infoButton);

  click(window, infoButton);

  QQuickItem *counts = nullptr;
  QVERIFY(QTest::qWaitFor([window, &counts] {
    counts = shownItem(window->contentItem(), u"infoCsvCounts"_s);
    return counts != nullptr;
  }));
  QCOMPARE(counts->property("text").toString(), u"2 columns, 1 row"_s);
  QQuickItem *format = shownItem(window->contentItem(), u"infoCsvFormat"_s);
  QVERIFY(format);
  QVERIFY2(format->property("text").toString().contains(u";"_s),
           qPrintable(format->property("text").toString()));
}

QTEST_MAIN(tst_CsvView)
#include "tst_csvview.moc"
