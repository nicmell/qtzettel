#include "appdata.h"
#include "appwindow.h"
#include "filestore.h"
#include "pdfengine.h"
#include "pdffile.h"
#include "pdfpagemodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QApplication>
#include <QBuffer>
#include <QByteArray>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QIODevice>
#include <QImage>
#include <QKeySequence>
#include <QList>
#include <QMarginsF>
#include <QMetaObject>
#include <QMetaProperty>
#include <QModelIndex>
#include <QObject>
#include <QPageSize>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfSelection>
#include <QPdfWriter>
#include <QPointF>
#include <QPointingDevice>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRect>
#include <QRectF>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSizeF>
#include <QString>
#include <QTest>
#include <QUrl>
#include <QVariant>
#include <QtQuickTest/quicktest.h>

#include <cmath>
#include <future>
#include <memory>
#include <optional>
#include <semaphore>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

// A PDF of `pages` pages of A4, each one filled with `color`.
QByteArray filledPdf(int pages, const QColor &color) {
  QByteArray bytes;
  QBuffer buffer(&bytes);
  if (!buffer.open(QIODevice::WriteOnly)) {
    return {};
  }
  QPdfWriter writer(&buffer);
  if (!writer.setPageSize(QPageSize(QPageSize::A4)) ||
      !writer.setPageMargins(QMarginsF())) {
    return {};
  }
  QPainter painter(&writer);
  for (int page = 0; page < pages; ++page) {
    if (page > 0 && !writer.newPage()) {
      return {};
    }
    painter.fillRect(QRect(0, 0, writer.width(), writer.height()), color);
  }
  return painter.end() ? bytes : QByteArray();
}

// A file of tests/data/pdf.
QByteArray resource(const QString &name) {
  QFile file(u":/data/pdf/"_s + name);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// True when the channels of `color` are within 8 of `expected`.
bool isNear(const QColor &color, const QColor &expected) {
  return qAbs(color.red() - expected.red()) <= 8 &&
         qAbs(color.green() - expected.green()) <= 8 &&
         qAbs(color.blue() - expected.blue()) <= 8;
}

// Holds the engine while it exists: the tasks after it wait.
class EngineHold {
public:
  EngineHold() {
    std::ignore = PdfEngine::instance()->run<void>(
        0, PdfEngine::Lane::Visible,
        [gate = m_gate](PdfEngine::Document *) { gate->acquire(); });
  }
  ~EngineHold() { release(); }
  Q_DISABLE_COPY_MOVE(EngineHold)

  void release() {
    if (!m_released) {
      m_released = true;
      m_gate->release();
    }
  }

private:
  std::shared_ptr<std::binary_semaphore> m_gate =
      std::make_shared<std::binary_semaphore>(0);
  bool m_released = false;
};

// Waits until the engine ran each task before this call, and the main thread
// took their answers.
bool engineIsIdle() {
  const auto done = std::make_shared<bool>(false);
  std::ignore =
      PdfEngine::instance()
          ->run<void>(0, PdfEngine::Lane::Thumbnail,
                      [](PdfEngine::Document *) {})
          .then(QCoreApplication::instance(), [done] { *done = true; });
  return QTest::qWaitFor([&done] { return *done; });
}

// Waits until the sizes of the pages came, and the window shows them.
bool settled(QQuickWindow *window) {
  for (int round = 0; round < 2; ++round) {
    if (!engineIsIdle() || !QQuickTest::qWaitForPolish(window)) {
      return false;
    }
  }
  return true;
}

// The window of `app` at `size`, with `path` open in the PDF view and its
// pages in the column.
QQuickWindow *openPdf(App &app, const QString &path,
                      QSize size = QSize(1000, 720)) {
  QQuickWindow *window = app.load(size);
  if (window == nullptr || !QTest::qWaitForWindowExposed(window) ||
      !QTest::qWaitFor(
          [&app] { return !app.workspace().repositoryId().isEmpty(); })) {
    return nullptr;
  }
  app.workspace().setDocumentPath(path);
  const bool shown = QTest::qWaitFor([window] {
    const auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
    return list != nullptr && list->isVisible() &&
           list->property("count").toInt() > 0;
  });
  return shown && settled(window) ? window : nullptr;
}

QObject *viewStateOf(const QQuickWindow *window) {
  return window->findChild<QObject *>(u"pdfViewState"_s);
}

// The current page of the PDF view, or -1 while the window has none.
int currentPageOf(const QQuickWindow *window) {
  const QObject *state = viewStateOf(window);
  return state != nullptr ? state->property("currentPage").toInt() : -1;
}

// The page `index` of the column, while the column has it.
QQuickItem *pageAt(const QQuickWindow *window, int index) {
  auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  QQuickItem *page = nullptr;
  if (list != nullptr) {
    QMetaObject::invokeMethod(list, "itemAtIndex",
                              Q_RETURN_ARG(QQuickItem *, page),
                              Q_ARG(int, index));
  }
  return page;
}

// The item of `page` that turns with the view, in pixels of the page.
QQuickItem *contentOf(const QQuickItem *page) {
  return page == nullptr ? nullptr
                         : page->findChild<QQuickItem *>(u"pdfPageContent"_s);
}

// Pixels of the view for each point of `page`.
qreal scaleOf(const QQuickItem *page) {
  const QSizeF points = page->property("pointSize").toSizeF();
  const QQuickItem *content = contentOf(page);
  return content == nullptr || points.isEmpty()
             ? 0
             : content->width() / points.width();
}

// The scene position of `point`, in points of `page`.
QPointF scenePoint(const QQuickItem *page, QPointF point) {
  const qreal scale = scaleOf(page);
  return contentOf(page)->mapToScene(point * scale);
}

// The place under `scenePoint`, in points of `page`.
QPointF pagePoint(const QQuickItem *page, QPointF scenePoint) {
  return contentOf(page)->mapFromScene(scenePoint) / scaleOf(page);
}

// Shows `place` of the view, a page from 0.
bool showPlace(QQuickWindow *window, int place) {
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  if (view == nullptr || !view->setProperty("place", place)) {
    return false;
  }
  return QTest::qWaitFor([window, place] {
           return viewStateOf(window)->property("currentPage").toInt() ==
                      place &&
                  pageAt(window, place) != nullptr;
         }) &&
         settled(window);
}

// Scrolls the column so that `point` of `page`, in points, is in the middle
// of the column. Gives its scene position then.
std::optional<QPointF> scrollTo(QQuickWindow *window, int page, QPointF point) {
  auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  const QQuickItem *item = pageAt(window, page);
  if (list == nullptr || item == nullptr) {
    return std::nullopt;
  }
  const QPointF middle = sceneRect(list).center();
  const QPointF scene = scenePoint(item, point);
  list->setProperty("contentY", list->property("contentY").toReal() +
                                    scene.y() - middle.y());
  list->setProperty("contentX", list->property("contentX").toReal() +
                                    scene.x() - middle.x());
  item = pageAt(window, page);
  if (item == nullptr || !settled(window)) {
    return std::nullopt;
  }
  const QPointF shown = scenePoint(item, point);
  return sceneRect(list).contains(shown) ? std::optional(shown) : std::nullopt;
}

// The rectangle of the character `index` of `page` of `pdf`, in points.
QRectF characterRect(QPdfDocument &pdf, int page, int index) {
  return pdf.getSelectionAtIndex(page, index, 1)
      .boundingRectangle()
      .normalized();
}

// The color of `window` at `scenePoint`.
QColor colorAt(QQuickWindow *window, QPointF scenePoint) {
  const QImage shot = window->grabWindow();
  return shot.pixelColor((scenePoint * window->devicePixelRatio()).toPoint());
}

// A touch screen of the tests.
QPointingDevice *touchScreen() {
  static QPointingDevice *const device = QTest::createTouchDevice();
  return device;
}

} // namespace

// The URLs that QDesktopServices opened.
class UrlCatcher : public QObject {
  Q_OBJECT

public:
  [[nodiscard]] const QList<QUrl> &urls() const { return m_urls; }

public Q_SLOTS:
  void open(const QUrl &url) { m_urls.append(url); }

private:
  QList<QUrl> m_urls;
};

// The pages whose image became ready, in the order of their images.
class ImageOrder : public QObject {
  Q_OBJECT

public:
  // Follows `image`, the image of the page `page`.
  void follow(QObject *image, int page) {
    m_pages.insert(image, page);
    const QMetaObject *type = image->metaObject();
    connect(image,
            type->property(type->indexOfProperty("status")).notifySignal(),
            this, metaObject()->method(metaObject()->indexOfSlot("changed()")));
  }
  [[nodiscard]] const QList<int> &ready() const { return m_ready; }

private Q_SLOTS:
  void changed() {
    const QObject *image = sender();
    // Image.Ready
    if (image != nullptr && image->property("status").toInt() == 1) {
      m_ready.append(m_pages.value(image, -1));
    }
  }

private:
  QHash<const QObject *, int> m_pages;
  QList<int> m_ready;
};

class tst_PdfView : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void pinchKeepsThePointUnderTheFingers();
  void rotationKeepsThePage();
  void fitWidthFollowsTheWindow();
  void selectionCopiesItsText();
  void dragScrollsOnATouchScreen();
  void webLinkAsksFirst();
  void fileAndScriptLinksDoNotOpen();
  void darkPagesInvertTheImage();
  void outlineGoesToItsPlace();
  void fileOpensAtItsLastPage();
  void positionGoesWithARename();
  void placeOnATurnedPageShowsItsPage();
  void reopenedFindKeepsItsTerm();
  void linkFromAnotherPdfShowsItsPage();
  void linkToABrokenPdfLeavesTheNextOne();
  void failedReadClosesTheDocument();
  void scrolledPagesGetTheirImagesFirst();
  void pageThatLeftDropsItsLinksAndMarks();
  void equalKeyZoomsIn();
  void goToPageShowsThatPageInTheCounter();
  void scrollAfterAJumpShowsThePageInTheMiddle();
};

void tst_PdfView::initTestCase() { QQuickStyle::setStyle(u"QtUiLib"_s); }

void tst_PdfView::init() { failOnUnexpectedWarnings(); }

void tst_PdfView::pinchKeepsThePointUnderTheFingers() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s);
  QVERIFY(window);
  const auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  QVERIFY(list);
  const QQuickItem *page = pageAt(window, 0);
  QVERIFY(page);
  const QRectF shown = sceneRect(list);
  const QPointF center(shown.left() + (shown.width() * 0.4),
                       shown.top() + (shown.height() * 0.5));
  const QPointF before = pagePoint(page, center);
  const qreal scaleBefore = scaleOf(page);

  QTest::touchEvent(window, touchScreen())
      .press(0, (center - QPointF(40, 0)).toPoint(), window)
      .press(1, (center + QPointF(40, 0)).toPoint(), window);
  for (int step = 1; step <= 10; ++step) {
    const QPointF spread(40 + (step * 10), 0);
    QTest::touchEvent(window, touchScreen())
        .move(0, (center - spread).toPoint(), window)
        .move(1, (center + spread).toPoint(), window);
  }
  QTest::touchEvent(window, touchScreen())
      .release(0, (center - QPointF(140, 0)).toPoint(), window)
      .release(1, (center + QPointF(140, 0)).toPoint(), window);

  page = pageAt(window, 0);
  QVERIFY(page);
  QVERIFY(scaleOf(page) > scaleBefore * 1.5);
  const QPointF after = pagePoint(page, center);
  QVERIFY2(qAbs(after.x() - before.x()) < 2 && qAbs(after.y() - before.y()) < 2,
           qPrintable(u"(%1, %2) went to (%3, %4)"_s.arg(before.x())
                          .arg(before.y())
                          .arg(after.x())
                          .arg(after.y())));
}

void tst_PdfView::rotationKeepsThePage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(10, Qt::gray)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"book.pdf"_s);
  QVERIFY(window);
  QVERIFY(showPlace(window, 5));
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  QVERIFY(view);

  QVERIFY(QMetaObject::invokeMethod(view, "rotate"));

  QCOMPARE(viewStateOf(window)->property("pageRotation").toInt(), 90);
  QCOMPARE(viewStateOf(window)->property("currentPage").toInt(), 5);
  const auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  const QQuickItem *page = pageAt(window, 5);
  QVERIFY(page);
  QVERIFY(sceneRect(page).contains(sceneRect(list).center()));
}

void tst_PdfView::fitWidthFollowsTheWindow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(3, Qt::gray)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"book.pdf"_s);
  QVERIFY(window);
  const auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  QVERIFY(list);
  const qreal listBefore = list->width();
  QVERIFY(sceneRect(contentOf(pageAt(window, 0))).width() > listBefore * 0.8);

  // Under 1200 px, the right panel is no column.
  window->setWidth(1180);

  QTRY_VERIFY(list->width() > listBefore + 100);
  QTRY_VERIFY(sceneRect(contentOf(pageAt(window, 0))).width() >
              list->width() * 0.8);
  QVERIFY(sceneRect(contentOf(pageAt(window, 0))).width() <= list->width());
}

void tst_PdfView::selectionCopiesItsText() {
  const QByteArray bytes = resource(u"outline.pdf"_s);
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, bytes));
  QBuffer buffer;
  buffer.setData(bytes);
  QVERIFY(buffer.open(QIODevice::ReadOnly));
  QPdfDocument pdf;
  pdf.load(&buffer);
  // The second page has /Rotate 90 in the file.
  const QString line = u"Second page"_s;
  const auto first = static_cast<int>(pdf.getAllText(1).text().indexOf(line));
  QVERIFY(first >= 0);
  const QRectF start = characterRect(pdf, 1, first);
  const QRectF end =
      characterRect(pdf, 1, first + static_cast<int>(line.size()) - 1);
  QGuiApplication::clipboard()->clear();
  App app(data);
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s);
  QVERIFY(window);
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  QVERIFY(view);
  QVERIFY(QMetaObject::invokeMethod(view, "zoomTo", Q_ARG(double, 2.0)));
  QVERIFY(QMetaObject::invokeMethod(view, "rotate"));
  QVERIFY(settled(window));
  QVERIFY(showPlace(window, 1));
  // From the outer edge of the first character to the outer edge of the
  // last one, along the line.
  const QPointF along = end.center() - start.center();
  const QPointF unit = along / qMax(1.0, std::hypot(along.x(), along.y()));
  const qreal half = qMax(start.width(), start.height()) / 2;
  const QPointF lineStart = start.center() - unit * half;
  const QPointF lineEnd = end.center() + unit * half;
  const auto from = scrollTo(window, 1, lineStart);
  QVERIFY(from);
  const QQuickItem *page = pageAt(window, 1);
  QVERIFY(page);
  QCOMPARE(scaleOf(page), 2.0);
  const QPointF until = scenePoint(page, lineEnd);

  QTest::mousePress(window, Qt::LeftButton, {}, from->toPoint());
  for (int step = 1; step <= 8; ++step) {
    QTest::mouseMove(window,
                     (*from + ((until - *from) * step / 8.0)).toPoint());
  }
  QTest::mouseRelease(window, Qt::LeftButton, {}, until.toPoint());
  const auto *selection = window->findChild<QObject *>(u"pdfSelection"_s);
  QVERIFY(selection);
  QTRY_VERIFY(!selection->property("text").toString().isEmpty());
  QTest::keySequence(window, QKeySequence::Copy);

  QCOMPARE(QGuiApplication::clipboard()->text().trimmed(), line);
}

void tst_PdfView::dragScrollsOnATouchScreen() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s);
  QVERIFY(window);
  const auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  QVERIFY(list);
  const QQuickItem *page = pageAt(window, 0);
  QVERIFY(page);
  // The line "Go to the third page" of the first page.
  const QPoint start = scenePoint(page, QPointF(60, 105)).toPoint();
  QVERIFY(sceneRect(list).contains(start));
  const qreal before = list->property("contentY").toReal();

  QTest::touchEvent(window, touchScreen()).press(0, start, window);
  for (int step = 1; step <= 10; ++step) {
    QTest::touchEvent(window, touchScreen())
        .move(0, start - QPoint(0, step * 30), window);
  }
  QTest::touchEvent(window, touchScreen())
      .release(0, start - QPoint(0, 300), window);

  QTRY_VERIFY(list->property("contentY").toReal() > before + 100);
  const auto *selection = window->findChild<QObject *>(u"pdfSelection"_s);
  QVERIFY(selection);
  QTest::qWait(100);
  QCOMPARE(selection->property("text").toString(), QString());
}

void tst_PdfView::webLinkAsksFirst() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  UrlCatcher catcher;
  QDesktopServices::setUrlHandler(u"https"_s, &catcher, "open");
  const auto unset =
      qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"https"_s); });
  App app(data);
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s);
  QVERIFY(window);
  const QQuickItem *page = pageAt(window, 0);
  QVERIFY(page);
  // The link of make-pdfs.py, /Rect [36 254 200 278] from the bottom of a
  // page of 400 points.
  const QPointF link = scenePoint(page, QPointF(118, 134));
  QTRY_VERIFY(!page->property("links").toList().isEmpty());

  QTest::mouseClick(window, Qt::LeftButton, {}, link.toPoint());

  auto *dialog = window->findChild<QQuickItem *>(u"pdfLinkDialog"_s);
  QVERIFY(dialog);
  QTRY_VERIFY(dialog->property("opened").toBool());
  QCOMPARE(dialog->property("address").toString(), u"https://example.com/"_s);
  QVERIFY(catcher.urls().isEmpty());
  QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
  QCOMPARE(catcher.urls(), QList<QUrl>{QUrl(u"https://example.com/"_s)});
}

void tst_PdfView::fileAndScriptLinksDoNotOpen() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  UrlCatcher catcher;
  QDesktopServices::setUrlHandler(u"file"_s, &catcher, "open");
  QDesktopServices::setUrlHandler(u"javascript"_s, &catcher, "open");
  const auto unset = qScopeGuard([] {
    QDesktopServices::unsetUrlHandler(u"file"_s);
    QDesktopServices::unsetUrlHandler(u"javascript"_s);
  });
  App app(data);
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s);
  QVERIFY(window);
  auto *dialog = window->findChild<QQuickItem *>(u"pdfLinkDialog"_s);
  QVERIFY(dialog);

  // As the link of a page.
  for (const QUrl &address : {QUrl(u"file:///nonexistent/qtzettel"_s),
                              QUrl(u"FILE:///nonexistent/qtzettel"_s),
                              QUrl(u"javascript:app.alert(1)"_s),
                              QUrl(u"JavaScript:app.alert(1)"_s)}) {
    QVERIFY(QMetaObject::invokeMethod(dialog, "ask", Q_ARG(QUrl, address)));
    QTRY_VERIFY(dialog->property("opened").toBool());
    QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
    QTRY_VERIFY(!dialog->property("opened").toBool());
  }

  QCOMPARE(catcher.urls(), QList<QUrl>());
}

void tst_PdfView::darkPagesInvertTheImage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"red.pdf"_s, filledPdf(1, Qt::red)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"red.pdf"_s);
  QVERIFY(window);
  const QQuickItem *page = pageAt(window, 0);
  QVERIFY(page);
  const QPointF middle = scenePoint(page, QPointF(100, 100));
  QTRY_VERIFY(isNear(colorAt(window, middle), Qt::red));

  QVERIFY(viewStateOf(window)->setProperty("dark", true));

  QTRY_VERIFY(isNear(colorAt(window, middle), Qt::cyan));
}

void tst_PdfView::outlineGoesToItsPlace() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  App app(data);
  // From 1200 px, the right panel is a column.
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s, QSize(1280, 800));
  QVERIFY(window);
  // Taller than the view, so that the top of the page leaves the place out
  // of view.
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  QVERIFY(view);
  QVERIFY(QMetaObject::invokeMethod(view, "zoomTo", Q_ARG(double, 5.0)));
  auto *tab = window->findChild<QQuickItem *>(u"pdfOutlineTab"_s);
  QVERIFY(tab);
  click(window, tab);
  auto *outline = window->findChild<QQuickItem *>(u"pdfOutlineList"_s);
  QVERIFY(outline);
  QTRY_COMPARE(outline->property("count").toInt(), 4);
  QQuickItem *bottom = nullptr;
  QTRY_VERIFY(QMetaObject::invokeMethod(outline, "itemAtIndex",
                                        Q_RETURN_ARG(QQuickItem *, bottom),
                                        Q_ARG(int, 3)) &&
              bottom != nullptr && bottom->isVisible());

  click(window, bottom);

  // "Bottom of the third page", /XYZ 0 80 from the bottom of a page of 400
  // points.
  QTRY_COMPARE(viewStateOf(window)->property("currentPage").toInt(), 2);
  QVERIFY(settled(window));
  const auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  const QRectF shown = sceneRect(list);
  const QPointF place = scenePoint(pageAt(window, 2), QPointF(0, 320));
  QVERIFY2(place.y() >= shown.top() - 1 && place.y() <= shown.bottom() + 1,
           qPrintable(u"%1 in %2 to %3"_s.arg(place.y())
                          .arg(shown.top())
                          .arg(shown.bottom())));
}

void tst_PdfView::fileOpensAtItsLastPage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(10, Qt::gray)));
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  App app(data);
  QQuickWindow *window = openPdf(app, u"book.pdf"_s);
  QVERIFY(window);
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  QVERIFY(view);
  QVERIFY(QMetaObject::invokeMethod(view, "zoomTo", Q_ARG(double, 2.0)));
  QVERIFY(showPlace(window, 6));
  app.workspace().setDocumentPath(u"note.md"_s);
  QTRY_COMPARE(app.workspace().documentPath(), u"note.md"_s);

  app.workspace().setDocumentPath(u"book.pdf"_s);

  QTRY_COMPARE(app.workspace().documentPath(), u"book.pdf"_s);
  QTRY_COMPARE(currentPageOf(window), 6);
  QCOMPARE(viewStateOf(window)->property("renderScale").toDouble(), 2.0);
}

void tst_PdfView::positionGoesWithARename() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(10, Qt::gray)));
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  App app(data);
  QQuickWindow *window = openPdf(app, u"book.pdf"_s);
  QVERIFY(window);
  QVERIFY(showPlace(window, 6));

  {
    // The rename waits on the worker while the timer of the place fires.
    const auto held = std::make_shared<std::promise<void>>();
    app.workspace().runOnWorker(
        [waiting = held->get_future().share()] { waiting.wait(); });
    const auto release = qScopeGuard([held] { held->set_value(); });
    // A change with no turn of the event loop before the rename, so that its
    // timer has not fired at any speed of the run.
    QVERIFY(viewStateOf(window)->setProperty("dark", true));
    app.workspace().rename({.path = u"book.pdf"_s, .newName = u"renamed"_s});
    QTest::qWait(1500);
  }

  QTRY_VERIFY(app.workspace().documentPath() != u"book.pdf"_s);
  const QString renamed = app.workspace().documentPath();
  app.workspace().setDocumentPath(u"note.md"_s);
  QTRY_COMPARE(app.workspace().documentPath(), u"note.md"_s);
  app.workspace().setDocumentPath(renamed);
  QTRY_COMPARE(app.workspace().documentPath(), renamed);
  QTRY_COMPARE(currentPageOf(window), 6);
  QVERIFY(viewStateOf(window)->property("dark").toBool());
}

void tst_PdfView::placeOnATurnedPageShowsItsPage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(10, Qt::gray)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"book.pdf"_s);
  QVERIFY(window);
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  QVERIFY(view);
  for (int turn = 0; turn < 3; ++turn) {
    QVERIFY(QMetaObject::invokeMethod(view, "rotate"));
  }
  QCOMPARE(viewStateOf(window)->property("pageRotation").toInt(), 270);
  QVERIFY(settled(window));

  // As a link or an entry of the outline.
  QVERIFY(view->setProperty("placeTop", 100.0));
  QVERIFY(view->setProperty("place", 4));

  QTRY_COMPARE(view->property("place").toInt(), -1);
  QVERIFY(settled(window));
  auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  int top = -1;
  QVERIFY(QMetaObject::invokeMethod(list, "topPage", Q_RETURN_ARG(int, top)));
  QCOMPARE(top, 4);
}

void tst_PdfView::reopenedFindKeepsItsTerm() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s);
  QVERIFY(window);
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  QVERIFY(view);
  QVERIFY(QMetaObject::invokeMethod(view, "openFind"));
  auto *field = window->findChild<QQuickItem *>(u"pdfFindField"_s);
  QVERIFY(field);
  QVERIFY(field->setProperty("text", u"third"_s));
  auto *finder = window->findChild<QObject *>(u"pdfFinder"_s);
  QVERIFY(finder);
  QTRY_COMPARE(finder->property("count").toInt(), 4);
  QVERIFY(QMetaObject::invokeMethod(view, "closeFind"));

  QVERIFY(QMetaObject::invokeMethod(view, "openFind"));

  QCOMPARE(field->property("text").toString(), u"third"_s);
  QTRY_COMPARE(finder->property("count").toInt(), 4);
}

void tst_PdfView::linkFromAnotherPdfShowsItsPage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(10, Qt::gray)));
  QVERIFY(data.put(*repository, u"short.pdf"_s, filledPdf(3, Qt::gray)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"short.pdf"_s);
  QVERIFY(window);
  const auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  QVERIFY(list);

  // As a link to book.pdf#page=8.
  app.workspace().openDocument(u"book.pdf"_s, u"page=8"_s);

  QTRY_COMPARE(list->property("count").toInt(), 10);
  QTRY_COMPARE(currentPageOf(window), 7);
  QVERIFY(settled(window));
  QCOMPARE(currentPageOf(window), 7);
}

void tst_PdfView::linkToABrokenPdfLeavesTheNextOne() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"short.pdf"_s, filledPdf(3, Qt::gray)));
  QVERIFY(data.put(*repository, u"broken.pdf"_s, "not a PDF file"));
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(10, Qt::gray)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"short.pdf"_s);
  QVERIFY(window);
  app.workspace().openDocument(u"broken.pdf"_s, u"page=8"_s);
  QTRY_VERIFY(window->findChild<QQuickItem *>(u"pdfProblem"_s)->isVisible());

  app.workspace().setDocumentPath(u"book.pdf"_s);

  const auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  QTRY_COMPARE(list->property("count").toInt(), 10);
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  QTRY_VERIFY(view->property("restored").toBool());
  QVERIFY(settled(window));
  QCOMPARE(currentPageOf(window), 0);
}

// After a failed read of the open file, the engine kept the document of the
// load before.
void tst_PdfView::failedReadClosesTheDocument() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(3, Qt::gray)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"book.pdf"_s);
  QVERIFY(window);
  QVERIFY(settled(window));
  const auto *file = window->findChild<PdfFile *>();
  QVERIFY(file);
  const QString path = data.filePath(*repository, u"book.pdf"_s);
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(4, Qt::gray)));
  QVERIFY(QFile::setPermissions(path, {}));
  const auto readable = qScopeGuard([&path] {
    std::ignore = QFile::setPermissions(path, QFileDevice::ReadOwner |
                                                  QFileDevice::WriteOwner);
  });

  app.workspace().refresh();

  QTRY_COMPARE(file->state(), PdfFile::State::Broken);
  const auto held = PdfEngine::instance()->run<bool>(
      file->number(), PdfEngine::Lane::Visible,
      [](PdfEngine::Document *document) { return document != nullptr; });
  QTRY_VERIFY(held.isFinished());
  QVERIFY(!held.result());
}

void tst_PdfView::scrolledPagesGetTheirImagesFirst() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"book.pdf"_s, filledPdf(60, Qt::gray)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"book.pdf"_s);
  QVERIFY(window);
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  QVERIFY(view && list);
  EngineHold hold;
  // Page 21 and its cache ask for their images while the engine waits.
  QVERIFY(view->setProperty("place", 20));
  QTRY_COMPARE(view->property("place").toInt(), -1);
  QVERIFY(QQuickTest::qWaitForPolish(window));
  QTest::qWait(400);

  // Page 21 goes above the view, into the cache of the column.
  QVERIFY(list->setProperty("contentY", list->property("contentY").toReal() +
                                            (list->height() * 1.2)));
  QVERIFY(QQuickTest::qWaitForPolish(window));
  QTest::qWait(400);

  const QRectF shown = sceneRect(list);
  QList<int> inView;
  ImageOrder order;
  int waiting = 0;
  for (int index = 0; index < 60; ++index) {
    QQuickItem *page = pageAt(window, index);
    auto *image = page != nullptr
                      ? page->findChild<QQuickItem *>(u"pdfPageImage"_s)
                      : nullptr;
    // Image.Loading
    if (image == nullptr || image->property("status").toInt() != 2) {
      continue;
    }
    order.follow(image, index);
    ++waiting;
    const QRectF rect = sceneRect(page);
    if (rect.bottom() > shown.top() && rect.top() < shown.bottom()) {
      inView.append(index);
    }
  }
  QVERIFY2(waiting > inView.size() && !inView.contains(20),
           qPrintable(u"%1 images wait, in view %2"_s.arg(waiting).arg(
               inView.size())));
  hold.release();

  QTRY_COMPARE(order.ready().size(), waiting);
  QVERIFY2(inView.contains(order.ready().constFirst()),
           qPrintable(u"page %1 came first"_s.arg(order.ready().constFirst())));
}

void tst_PdfView::pageThatLeftDropsItsLinksAndMarks() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(
      data.put(*repository, u"numbered.pdf"_s, resource(u"numbered.pdf"_s)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"numbered.pdf"_s);
  QVERIFY(window);
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  QVERIFY(view);
  auto *file = view->property("pdfFile").value<PdfFile *>();
  QVERIFY(file);
  QVERIFY(QMetaObject::invokeMethod(view, "openFind"));
  auto *field = window->findChild<QQuickItem *>(u"pdfFindField"_s);
  QVERIFY(field);
  QVERIFY(field->setProperty("text", u"page"_s));
  auto *finder = window->findChild<QObject *>(u"pdfFinder"_s);
  QVERIFY(finder);
  QTRY_COMPARE(finder->property("count").toInt(), 40);
  QVERIFY(settled(window));
  QSignalSpy changed(file->pages(), &PdfPageModel::dataChanged);
  {
    const EngineHold hold;
    QVERIFY(view->setProperty("place", 20));
    QTRY_COMPARE(view->property("place").toInt(), -1);
    QVERIFY(pageAt(window, 20));
    // The page asks for its links and its marks.
    QTest::qWait(50);

    QVERIFY(view->setProperty("place", 2));

    QTRY_COMPARE(view->property("place").toInt(), -1);
    QVERIFY(QQuickTest::qWaitForPolish(window));
    QTRY_VERIFY(pageAt(window, 20) == nullptr);
  }

  QVERIFY(engineIsIdle());
  QVERIFY(engineIsIdle());
  int cameFor20 = 0;
  for (const QList<QVariant> &change : std::as_const(changed)) {
    const auto roles = change.at(2).value<QList<int>>();
    if (change.at(0).toModelIndex().row() == 20 &&
        (roles.contains(PdfPageModel::LinksRole) ||
         roles.contains(PdfPageModel::MarksRole))) {
      ++cameFor20;
    }
  }
  QCOMPARE(cameFor20, 0);
}

// Ctrl+= is the key of Ctrl++ without Shift on a US keyboard.
void tst_PdfView::equalKeyZoomsIn() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s);
  QVERIFY(window);
  const QObject *state = viewStateOf(window);
  QVERIFY(state);
  const qreal scale = state->property("renderScale").toReal();

  QTest::keyClick(window, Qt::Key_Equal, Qt::ControlModifier);

  QTRY_VERIFY(state->property("renderScale").toReal() > scale);
}

// Page 2 of outline.pdf is turned, so page 3 is under the middle of the view
// after a jump to page 2.
void tst_PdfView::goToPageShowsThatPageInTheCounter() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s, QSize(1280, 800));
  QVERIFY(window);
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  QVERIFY(view);

  QVERIFY(QMetaObject::invokeMethod(view, "goToPage", Q_ARG(int, 1)));

  QVERIFY(settled(window));
  QCOMPARE(currentPageOf(window), 1);
}

// A drag of the scroll bar moves the column with no movementStarted().
void tst_PdfView::scrollAfterAJumpShowsThePageInTheMiddle() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Papers"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  App app(data);
  QQuickWindow *window = openPdf(app, u"outline.pdf"_s, QSize(1280, 800));
  QVERIFY(window);
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  QVERIFY(view);
  QVERIFY(list);
  QVERIFY(QMetaObject::invokeMethod(view, "goToPage", Q_ARG(int, 1)));
  QVERIFY(settled(window));
  QCOMPARE(currentPageOf(window), 1);
  const QQuickItem *last = pageAt(window, 2);
  QVERIFY(last);

  // The middle of the view 20 px into the last page, with page 1 above it.
  QVERIFY(list->setProperty("contentY", last->y() - (list->height() / 2) + 20));

  QVERIFY(settled(window));
  QVERIFY(pageAt(window, 1) != nullptr);
  QCOMPARE(currentPageOf(window), 2);
}

int main(int argc, char *argv[]) {
  // Qt Quick holds a touch move until the next frame and merges it with the
  // moves after it, so a pinch saw 1.4 to 2.4 times of its 3.5 times, by the
  // timing of the frames (144 runs, 12 at once, 2026-12-17).
  qputenv("QML_NO_TOUCH_COMPRESSION", "1");
  const QApplication app(argc, argv);
  tst_PdfView test;
  return QTest::qExec(&test, argc, argv);
}

#include "tst_pdfview.moc"
