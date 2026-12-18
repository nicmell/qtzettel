#include "appdata.h"
#include "appwindow.h"
#include "imagefile.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QApplication>
#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QMetaObject>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QPointingDevice>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSize>
#include <QTest>
#include <QUrl>
#include <QWheelEvent>

#include <optional>

using namespace Qt::StringLiterals;

namespace {

// The window of `app` at 1000 × 720, with `path` open in the image view.
QQuickWindow *openImage(App &app, const QString &path) {
  QQuickWindow *window = app.load({1000, 720});
  if (window == nullptr || !QTest::qWaitForWindowExposed(window) ||
      !QTest::qWaitFor(
          [&app] { return !app.workspace().repositoryId().isEmpty(); })) {
    return nullptr;
  }
  app.workspace().setDocumentPath(path);
  const bool shown = QTest::qWaitFor([window] {
    const auto *view = window->findChild<QQuickItem *>(u"imageView"_s);
    return view != nullptr && view->isVisible();
  });
  return shown ? window : nullptr;
}

// The image item of the view, once its pixels are there.
QQuickItem *readyImage(const QQuickWindow *window) {
  QQuickItem *image = nullptr;
  const bool ready = QTest::qWaitFor([window, &image] {
    image = window->findChild<QQuickItem *>(u"imageItem"_s);
    // Image.Ready
    return image != nullptr && image->property("status").toInt() == 1;
  });
  return ready ? image : nullptr;
}

// The item `name` of `window`, once it shows.
QQuickItem *shown(const QQuickWindow *window, const QString &name) {
  QQuickItem *item = nullptr;
  const bool found = QTest::qWaitFor([window, &name, &item] {
    item = window->findChild<QQuickItem *>(name);
    return item != nullptr && item->isVisible();
  });
  return found ? item : nullptr;
}

QImage filled(QSize size, const QColor &color) {
  QImage image(size, QImage::Format_RGB32);
  image.fill(color);
  return image;
}

// The color of `window` at the center of `item`, which the window shows.
QColor colorAtCenterOf(QQuickWindow *window, const QQuickItem *item) {
  const QImage shot = window->grabWindow();
  const QPointF center =
      item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
  return shot.pixelColor((center * window->devicePixelRatio()).toPoint());
}

} // namespace

class tst_ImageView : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void photoStandsUpright();
  void imageOverTheLimitSaysSo();
  void brokenImageSaysSo();
  void vectorIsSharpAfterAZoom();
  void zoomKeepsThePointUnderThePointer();
  void changedImageShowsAgain();
  void nextImageDropsTheOldOneAtOnce();
  void informationShowsNoSizeBeforeItIsKnown();
  void smallImageFitsAtMost800Percent();
  void deepImageOverTheLimitSaysSo();
  void refreshKeepsTheTurnOfTheImage();
  void equalKeyZoomsIn();
};

void tst_ImageView::initTestCase() { QQuickStyle::setStyle(u"QtUiLib"_s); }

void tst_ImageView::init() { failOnUnexpectedWarnings(); }

void tst_ImageView::photoStandsUpright() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QByteArray jpeg;
  QBuffer buffer(&jpeg);
  QVERIFY(buffer.open(QIODevice::WriteOnly));
  QVERIFY(filled({40, 20}, Qt::red).save(&buffer, "jpeg"));
  // After the start of the image: EXIF with orientation 6, the camera on its
  // side. QImageWriter turns the pixels instead.
  jpeg.insert(2, QByteArray("\xff\xe1\x00\x22"
                            "Exif\x00\x00MM\x00\x2a\x00\x00\x00\x08"
                            "\x00\x01\x01\x12\x00\x03\x00\x00\x00\x01"
                            "\x00\x06\x00\x00\x00\x00\x00\x00",
                            36));
  QVERIFY(data.put(*repository, u"photo.jpg"_s, jpeg));
  App app(data);
  QQuickWindow *window = openImage(app, u"photo.jpg"_s);
  QVERIFY(window);

  const QQuickItem *image = readyImage(window);

  QVERIFY(image);
  QCOMPARE(image->implicitWidth(), 20.0);
  QCOMPARE(image->implicitHeight(), 40.0);
  QCOMPARE(image->width() / image->height(), 0.5);
}

void tst_ImageView::imageOverTheLimitSaysSo() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(filled({1000, 800}, Qt::blue)
              .save(data.filePath(*repository, u"large.png"_s)));
  const int limit = QImageReader::allocationLimit();
  QImageReader::setAllocationLimit(1);
  const auto restore =
      qScopeGuard([limit] { QImageReader::setAllocationLimit(limit); });
  QTest::ignoreMessage(QtWarningMsg,
                       QRegularExpression(u"exceeds the current allocation"_s));
  QTest::ignoreMessage(QtWarningMsg,
                       QRegularExpression(u"Error decoding.*large\\.png"_s));
  App app(data);

  QQuickWindow *window = openImage(app, u"large.png"_s);

  QVERIFY(window);
  QVERIFY(shown(window, u"imageProblem"_s));
  QVERIFY(shown(window, u"imageShowInFolderButton"_s));
}

void tst_ImageView::brokenImageSaysSo() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.png"_s, "This is text.\n"));
  App app(data);

  QQuickWindow *window = openImage(app, u"a.png"_s);

  QVERIFY(window);
  const QQuickItem *problem = shown(window, u"imageProblem"_s);
  QVERIFY(problem);
  QVERIFY(!problem->property("text").toString().isEmpty());
  const auto *button =
      window->findChild<QQuickItem *>(u"imageShowInFolderButton"_s);
  QVERIFY(button);
  QVERIFY(!button->isVisible());
}

void tst_ImageView::vectorIsSharpAfterAZoom() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"shape.svg"_s,
                   "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"600\" "
                   "height=\"600\"><rect width=\"600\" height=\"600\" "
                   "fill=\"green\"/></svg>\n"));
  App app(data);
  QQuickWindow *window = openImage(app, u"shape.svg"_s);
  QVERIFY(window);
  QCOMPARE(window->devicePixelRatio(), 2.0);
  QVERIFY(readyImage(window));
  auto *view = window->findChild<QQuickItem *>(u"imageView"_s);
  QVERIFY(view);

  QVERIFY(QMetaObject::invokeMethod(view, "zoomAt", Q_ARG(double, 8.0),
                                    Q_ARG(QPointF, QPointF(10, 10))));

  // 600 × 8 logical pixels, at most 4096 pixels of the device.
  QTRY_COMPARE(window->findChild<QQuickItem *>(u"imageItem"_s)
                   ->property("sourceSize")
                   .toSize(),
               QSize(2048, 2048));
  QVERIFY(readyImage(window));
  const auto *flick = window->findChild<QQuickItem *>(u"imageFlickable"_s);
  QVERIFY(flick);
  QCOMPARE(colorAtCenterOf(window, flick), QColor(0, 128, 0));
}

void tst_ImageView::zoomKeepsThePointUnderThePointer() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(filled({400, 300}, Qt::red)
              .save(data.filePath(*repository, u"wide.png"_s)));
  App app(data);
  QQuickWindow *window = openImage(app, u"wide.png"_s);
  QVERIFY(window);
  const QQuickItem *image = readyImage(window);
  QVERIFY(image);
  const auto *flick = window->findChild<QQuickItem *>(u"imageFlickable"_s);
  QVERIFY(flick);
  // The image fills the width of the view and not its height: while it is
  // lower than the view, it stays in the middle.
  const QPointF pointer =
      flick->mapToScene(QPointF(flick->width() * 0.3, flick->height() * 0.5));
  const QPointF before = image->mapFromScene(pointer);
  const QSizeF sizeBefore = image->size();

  for (int step = 0; step < 3; ++step) {
    QWheelEvent wheel(pointer, window->mapToGlobal(pointer), {}, {0, 120},
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false,
                      Qt::MouseEventNotSynthesized,
                      QPointingDevice::primaryPointingDevice());
    QGuiApplication::sendEvent(window, &wheel);
  }

  QVERIFY(image->width() > sizeBefore.width() * 1.5);
  const QPointF after = image->mapFromScene(pointer);
  QCOMPARE(qRound(after.x() / image->width() * 1000),
           qRound(before.x() / sizeBefore.width() * 1000));
  QCOMPARE(qRound(after.y() / image->height() * 1000),
           qRound(before.y() / sizeBefore.height() * 1000));
}

void tst_ImageView::changedImageShowsAgain() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QString file = data.filePath(*repository, u"dot.png"_s);
  QVERIFY(filled({40, 40}, Qt::red).save(file));
  App app(data);
  QQuickWindow *window = openImage(app, u"dot.png"_s);
  QVERIFY(window);
  const QQuickItem *image = readyImage(window);
  QVERIFY(image);
  QTRY_COMPARE(colorAtCenterOf(window, image), QColor(Qt::red).toRgb());

  QVERIFY(filled({40, 40}, Qt::blue).save(file));
  app.workspace().refresh();

  QTRY_COMPARE(colorAtCenterOf(window, image), QColor(Qt::blue).toRgb());
}

// While the next image read its header, the view kept the URL and the size of
// the image before.
void tst_ImageView::nextImageDropsTheOldOneAtOnce() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(
      filled({40, 40}, Qt::red).save(data.filePath(*repository, u"a.png"_s)));
  QVERIFY(
      filled({20, 10}, Qt::blue).save(data.filePath(*repository, u"b.png"_s)));
  App app(data);
  QQuickWindow *window = openImage(app, u"a.png"_s);
  QVERIFY(window);
  QVERIFY(readyImage(window));
  const auto *file = window->findChild<ImageFile *>();
  QVERIFY(file);
  QTRY_COMPARE(file->size(), QSize(40, 40));
  QUrl urlAtTheChange;
  QSize sizeAtTheChange;
  const QObject receiver;
  // After the connection of the image file, so it runs after its read().
  QObject::connect(&app.workspace(), &Workspace::documentChanged, &receiver,
                   [file, &urlAtTheChange, &sizeAtTheChange] {
                     urlAtTheChange = file->url();
                     sizeAtTheChange = file->size();
                   });

  app.workspace().setDocumentPath(u"b.png"_s);

  QTRY_COMPARE(app.workspace().documentPath(), u"b.png"_s);
  QCOMPARE(urlAtTheChange, QUrl());
  QCOMPARE(sizeAtTheChange, QSize());
  QTRY_COMPARE(file->size(), QSize(20, 10));
}

// While the next image read, the information showed "-1 × -1 pixels".
void tst_ImageView::informationShowsNoSizeBeforeItIsKnown() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(
      filled({40, 40}, Qt::red).save(data.filePath(*repository, u"a.png"_s)));
  QVERIFY(
      filled({20, 10}, Qt::blue).save(data.filePath(*repository, u"b.png"_s)));
  App app(data);
  QQuickWindow *window = openImage(app, u"a.png"_s);
  QVERIFY(window);
  QVERIFY(readyImage(window));
  // The button of the bar folds into "More" on a narrow device.
  auto *dialog = window->findChild<QObject *>(u"noteInfoDialog"_s);
  QVERIFY(dialog);
  QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
  QPointer<QQuickItem> sizeLabel;
  QVERIFY(QTest::qWaitFor([window, &sizeLabel] {
    sizeLabel = window->findChild<QQuickItem *>(u"infoImageSize"_s);
    return sizeLabel != nullptr && sizeLabel->isVisible();
  }));
  QTRY_COMPARE(sizeLabel->property("text").toString(), u"40 × 40 pixels"_s);
  std::optional<QString> textAtTheChange;
  const QObject receiver;
  // After the connection of the image file, so it runs after its read().
  QObject::connect(&app.workspace(), &Workspace::documentChanged, &receiver,
                   [&sizeLabel, &textAtTheChange] {
                     if (sizeLabel) {
                       textAtTheChange = sizeLabel->property("text").toString();
                     }
                   });

  app.workspace().setDocumentPath(u"b.png"_s);

  QTRY_COMPARE(app.workspace().documentPath(), u"b.png"_s);
  QVERIFY(textAtTheChange);
  QCOMPARE(*textAtTheChange, QString());
}

void tst_ImageView::smallImageFitsAtMost800Percent() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(filled({16, 16}, Qt::red)
              .save(data.filePath(*repository, u"icon.png"_s)));
  App app(data);

  QQuickWindow *window = openImage(app, u"icon.png"_s);

  QVERIFY(window);
  QVERIFY(readyImage(window));
  const auto *view = window->findChild<QQuickItem *>(u"imageView"_s);
  QVERIFY(view);
  QCOMPARE(view->property("shownZoom").toDouble(), 8.0);
}

void tst_ImageView::deepImageOverTheLimitSaysSo() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  // 16 bits a channel: 8 bytes a pixel, 2.9 MB decoded. At 4 bytes a pixel it
  // would be 1.4 MB, under the limit.
  QImage deep(600, 600, QImage::Format_RGBA64);
  deep.fill(Qt::blue);
  QVERIFY(deep.save(data.filePath(*repository, u"deep.png"_s)));
  const int limit = QImageReader::allocationLimit();
  QImageReader::setAllocationLimit(2);
  const auto restore =
      qScopeGuard([limit] { QImageReader::setAllocationLimit(limit); });
  QTest::ignoreMessage(QtWarningMsg,
                       QRegularExpression(u"exceeds the current allocation"_s));
  QTest::ignoreMessage(QtWarningMsg,
                       QRegularExpression(u"Error decoding.*deep\\.png"_s));
  App app(data);

  QQuickWindow *window = openImage(app, u"deep.png"_s);

  QVERIFY(window);
  QVERIFY(shown(window, u"imageProblem"_s));
  QVERIFY(shown(window, u"imageShowInFolderButton"_s));
}

void tst_ImageView::refreshKeepsTheTurnOfTheImage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(filled({40, 20}, Qt::red)
              .save(data.filePath(*repository, u"wide.png"_s)));
  App app(data);
  QQuickWindow *window = openImage(app, u"wide.png"_s);
  QVERIFY(window);
  QVERIFY(readyImage(window));
  auto *view = window->findChild<QQuickItem *>(u"imageView"_s);
  QVERIFY(view);
  QVERIFY(QMetaObject::invokeMethod(view, "rotate"));
  QCOMPARE(view->property("turns").toInt(), 1);
  QSignalSpy reread(&app.workspace(), &Workspace::documentChanged);

  app.workspace().refresh();

  QVERIFY(reread.wait());
  // The header of the image is read on the global thread pool.
  QTest::qWait(500);
  QCOMPARE(view->property("turns").toInt(), 1);
}

// Ctrl+= is the key of Ctrl++ without Shift on a US keyboard.
void tst_ImageView::equalKeyZoomsIn() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QImage photo(640, 480, QImage::Format_RGB32);
  photo.fill(Qt::darkCyan);
  QVERIFY(photo.save(data.filePath(*repository, u"photo.png"_s)));
  App app(data);
  QQuickWindow *window = openImage(app, u"photo.png"_s);
  QVERIFY(window);
  QVERIFY(readyImage(window));
  const auto *view = window->findChild<QQuickItem *>(u"imageView"_s);
  const qreal zoom = view->property("shownZoom").toReal();

  QTest::keyClick(window, Qt::Key_Equal, Qt::ControlModifier);

  QTRY_VERIFY(view->property("shownZoom").toReal() > zoom);
}

int main(int argc, char *argv[]) {
  // vectorIsSharpAfterAZoom: with a ratio of 1, an SVG that goes empty at
  // 800% shows.
  qputenv("QT_SCALE_FACTOR", "2");
  const QApplication app(argc, argv);
  tst_ImageView test;
  return QTest::qExec(&test, argc, argv);
}

#include "tst_imageview.moc"
