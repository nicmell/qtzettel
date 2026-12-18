#include "appdata.h"
#include "appwindow.h"
#include "csvformat.h"
#include "csvsession.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QByteArray>
#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QFuture>
#include <QGuiApplication>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQmlListReference>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSet>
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
  void informationRowsShareOneColumn();
  void columnHoldsItsWidestCellWithAnotherAppFont();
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

  QVERIFY(QTest::qWaitFor([window] {
    return shownItem(window->contentItem(), u"infoMenuItem"_s) != nullptr;
  }));
  auto *view = window->findChild<QQuickItem *>(u"csvView"_s);
  QVERIFY(view);
  const QQmlListReference actions(view, "actions");
  QVERIFY(actions.count() > 0);
  for (qsizetype index = 0; index < actions.count(); ++index) {
    const QObject *action = actions.at(index);
    const QString name = action->property("name").toString();
    if (!action->property("shown").toBool()) {
      continue;
    }
    QVERIFY2(shownItem(window->contentItem(), name) != nullptr ||
                 shownItem(window->contentItem(), name + u"MenuItem"_s) !=
                     nullptr,
             qPrintable(name));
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

void tst_CsvView::informationRowsShareOneColumn() {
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
  const QQuickItem *name = shownItem(window->contentItem(), u"infoName"_s);
  QVERIFY(name);
  QTRY_COMPARE(qRound(counts->mapToScene({0, 0}).x()),
               qRound(name->mapToScene({0, 0}).x()));
  // The labels of the first column.
  QStringList labels;
  const QList<QQuickItem *> cells = name->parentItem()->childItems();
  for (const QQuickItem *cell : cells) {
    if (cell->isVisible() && cell->x() < name->x()) {
      labels.append(cell->property("text").toString());
    }
  }
  QCOMPARE(QSet<QString>(labels.cbegin(), labels.cend()).size(), labels.size());
}

// On Android the default family of the app is not the family of the cells.
void tst_CsvView::columnHoldsItsWidestCellWithAnotherAppFont() {
  // Qt warns once, at the first look for a missing family. The look for
  // "Sans Serif" gives the warning that failOnUnexpectedWarnings() allows;
  // with another font of the app, the first look was for "Monospace".
  std::ignore = QFontInfo(QFont(u"Sans Serif"_s)).family();
  const QFont appFont = QGuiApplication::font();
  const auto restore =
      qScopeGuard([&appFont] { QGuiApplication::setFont(appFont); });
  // The family that gives "W" its least width, of the families that the font
  // database has: a missing or hidden one makes Qt look for an alias.
  const auto widthOf = [](const QString &family) {
    QFont font(family);
    font.setPixelSize(14);
    return QFontMetricsF(font).horizontalAdvance(u"W"_s);
  };
  QStringList families = QFontDatabase::families();
  families.removeIf(
      [](const QString &family) { return family.startsWith(u'.'); });
  QVERIFY(!families.isEmpty());
  const QString narrowest = *std::ranges::min_element(
      families, {},
      [&widthOf](const QString &family) { return widthOf(family); });
  QVERIFY2(widthOf(narrowest) < widthOf(u"Lato"_s), qPrintable(narrowest));
  QGuiApplication::setFont(QFont(narrowest));
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"table.csv"_s, "name\nWWWWWWWWWWWW\n"));
  App app(data);

  QQuickWindow *window = openTable(app, u"table.csv"_s);

  QVERIFY(window);
  const QQuickItem *cell = delegateAt(window, u"csvCell"_s, 0, 0);
  QVERIFY(cell);
  const auto *text = cell->findChild<QQuickItem *>(u"csvCellText"_s);
  QVERIFY(text);
  QTRY_VERIFY2(!text->property("truncated").toBool(),
               qPrintable(text->property("font").value<QFont>().family()));
}

QTEST_MAIN(tst_CsvView)
#include "tst_csvview.moc"
