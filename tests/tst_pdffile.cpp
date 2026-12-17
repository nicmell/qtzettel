#include "appdata.h"
#include "formatregistry.h"
#include "markdownformat.h"
#include "pdfengine.h"
#include "pdffile.h"
#include "pdffinder.h"
#include "pdfformat.h"
#include "pdfimageprovider.h"
#include "pdfpagemodel.h"
#include "pdfselection.h"
#include "repository.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFuture>
#include <QIODevice>
#include <QImage>
#include <QList>
#include <QMarginsF>
#include <QMetaObject>
#include <QObject>
#include <QPageSize>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfWriter>
#include <QQuickImageResponse>
#include <QQuickTextureFactory>
#include <QRect>
#include <QRectF>
#include <QSignalSpy>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QThread>
#include <QThreadPool>
#include <QUrl>
#include <QUuid>
#include <QtClassHelperMacros>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <semaphore>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

const FormatRegistry &pdfFormats() {
  static const FormatRegistry formats = [] {
    FormatRegistry made;
    std::ignore = made.add(std::make_unique<MarkdownFormat>());
    std::ignore = made.add(std::make_unique<PdfFormat>());
    return made;
  }();
  return formats;
}

// A PDF of `pages` pages of `size`, each one filled with the color that
// `colorOf` gives for its index.
QByteArray pdfOf(int pages, const QPageSize &size,
                 const std::function<QColor(int)> &colorOf) {
  QByteArray bytes;
  QBuffer buffer(&bytes);
  if (!buffer.open(QIODevice::WriteOnly)) {
    return {};
  }
  QPdfWriter writer(&buffer);
  if (!writer.setPageSize(size) || !writer.setPageMargins(QMarginsF())) {
    return {};
  }
  QPainter painter(&writer);
  for (int page = 0; page < pages; ++page) {
    if (page > 0 && !writer.newPage()) {
      return {};
    }
    painter.fillRect(QRect(0, 0, writer.width(), writer.height()),
                     colorOf(page));
  }
  return painter.end() ? bytes : QByteArray();
}

QByteArray grayPdf(int pages) {
  return pdfOf(pages, QPageSize(QPageSize::A4),
               [](int) { return QColor(Qt::gray); });
}

// A file of tests/data/pdf.
QByteArray resource(const QString &name) {
  QFile file(u":/data/pdf/"_s + name);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// True when the channels of `color` are within 8 of `expected`.
bool isNear(const QColor &color, const QColor &expected) {
  return std::abs(color.red() - expected.red()) <= 8 &&
         std::abs(color.green() - expected.green()) <= 8 &&
         std::abs(color.blue() - expected.blue()) <= 8;
}

// A repository of a data folder of the test, and its workspace.
class Papers {
public:
  Papers() : m_repository(m_data.addRepository(u"Papers"_s)) {}
  Q_DISABLE_COPY_MOVE(Papers)

  [[nodiscard]] bool isValid() const {
    return m_data.isValid() && m_repository.has_value();
  }
  [[nodiscard]] bool put(const QString &path, const QByteArray &bytes) const {
    return m_repository && !bytes.isEmpty() &&
           m_data.put(*m_repository, path, bytes);
  }
  // Opens the workspace with no document.
  [[nodiscard]] bool start() {
    m_workspace.emplace(m_data.path(), pdfFormats(), thursdayMorning);
    return QTest::qWaitFor(
        [this] { return !m_workspace->repositoryId().isEmpty(); });
  }
  // Opens the workspace with the document at `path`.
  [[nodiscard]] bool open(const QString &path) {
    if (!start()) {
      return false;
    }
    m_workspace->setDocumentPath(path);
    return QTest::qWaitFor(
        [this, &path] { return m_workspace->documentPath() == path; });
  }
  Workspace &workspace() { return *m_workspace; }
  // Ends the workspace, as the end of the app does.
  void close() { m_workspace.reset(); }
  // As a sync that writes `bytes` to the file at `path`.
  [[nodiscard]] bool sync(const QString &path, const QByteArray &bytes) {
    if (!put(path, bytes)) {
      return false;
    }
    m_workspace->afterSync(QUuid::fromString(m_workspace->repositoryId()),
                           {path});
    return true;
  }

private:
  AppData m_data;
  std::expected<Repository, QString> m_repository;
  std::optional<Workspace> m_workspace;
};

// The preview of the document at `path` in the root of the open repository.
QString previewOf(Workspace &workspace, const QString &path) {
  auto listed = workspace.listFolder({}, {});
  if (!QTest::qWaitFor([&listed] { return listed.isFinished(); })) {
    return {};
  }
  const auto content = listed.result();
  if (!content) {
    return {};
  }
  const auto found =
      std::ranges::find(content->notes, path, &IndexedDocument::path);
  return found != content->notes.cend() ? found->preview : QString();
}

// The ID that Qt Quick gives the image provider for `source`.
QString idOf(const QUrl &source) {
  return source.toString(QUrl::RemoveScheme | QUrl::RemoveAuthority).mid(1);
}

// What a response of the image provider gave.
struct Answer {
  bool finished = false;
  QImage image;
  QString error;
};

Answer answerOf(PdfImageProvider &provider, const QUrl &source, QSize size) {
  const std::unique_ptr<QQuickImageResponse> response(
      provider.requestImageResponse(idOf(source), size));
  Answer answer;
  if (!response) {
    return answer;
  }
  QObject::connect(response.get(), &QQuickImageResponse::finished,
                   response.get(), [&answer] { answer.finished = true; });
  if (!QTest::qWaitFor([&answer] { return answer.finished; })) {
    return answer;
  }
  answer.error = response->errorString();
  const std::unique_ptr<QQuickTextureFactory> factory(
      response->textureFactory());
  if (factory) {
    answer.image = factory->image();
  }
  return answer;
}

QColor centerOf(const QImage &image) {
  return image.pixelColor(image.width() / 2, image.height() / 2);
}

// The smallest rectangle of `image` that holds each red pixel.
QRect redBoxOf(const QImage &image) {
  QRect box;
  for (int row = 0; row < image.height(); ++row) {
    for (int column = 0; column < image.width(); ++column) {
      if (isNear(image.pixelColor(column, row), Qt::red)) {
        box |= QRect(column, row, 1, 1);
      }
    }
  }
  return box;
}

// Holds the engine, as a long task does, until the end of the scope.
class EngineHold {
public:
  EngineHold() {
    std::ignore = PdfEngine::instance()->run<void>(
        0, PdfEngine::Lane::Visible,
        [gate = m_gate](PdfEngine::Document *) { gate->acquire(); });
  }
  ~EngineHold() { m_gate->release(); }
  Q_DISABLE_COPY_MOVE(EngineHold)

private:
  std::shared_ptr<std::binary_semaphore> m_gate =
      std::make_shared<std::binary_semaphore>(0);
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

// Waits until the worker of `workspace` did each task before this call, and
// the main thread took their answers.
bool workerIsIdle(Workspace &workspace) {
  const auto done = std::make_shared<bool>(false);
  workspace.runOnWorker([done] {
    QMetaObject::invokeMethod(
        QCoreApplication::instance(), [done] { *done = true; },
        Qt::QueuedConnection);
  });
  return QTest::qWaitFor([&done] { return *done; });
}

// The engine renders the pages of `bytes` with a document of its own, with
// no pause, until the end of the scope, or for 10 s at most.
class BusyEngine {
public:
  explicit BusyEngine(const QByteArray &bytes)
      : m_render(PdfEngine::instance()->run<void>(
            0, PdfEngine::Lane::Visible,
            [bytes, stop = m_stop,
             rendering = m_rendering](PdfEngine::Document *) {
              QBuffer buffer;
              buffer.setData(bytes);
              if (!buffer.open(QIODevice::ReadOnly)) {
                return;
              }
              QPdfDocument pdf;
              pdf.load(&buffer);
              QElapsedTimer timer;
              timer.start();
              *rendering = pdf.pageCount() > 0;
              for (int page = 0; *rendering && !*stop; ++page) {
                std::ignore = pdf.render(page % pdf.pageCount(), {800, 1100});
                *rendering = timer.durationElapsed() < 10s;
              }
            })) {}
  ~BusyEngine() {
    m_stop->store(true);
    m_render.waitForFinished();
  }
  Q_DISABLE_COPY_MOVE(BusyEngine)

  // True while the renders run.
  [[nodiscard]] bool isRendering() const { return m_rendering->load(); }

private:
  std::shared_ptr<std::atomic_bool> m_stop =
      std::make_shared<std::atomic_bool>(false);
  std::shared_ptr<std::atomic_bool> m_rendering =
      std::make_shared<std::atomic_bool>(false);
  QFuture<void> m_render;
};

// True when `call` returns in less than 50 ms.
bool returnsAtOnce(const std::function<void()> &call) {
  QElapsedTimer timer;
  timer.start();
  call();
  return timer.elapsed() < 50;
}

// Takes the events of the main thread for `duration`. False when one of them
// takes 50 ms or more.
bool eventsReturnAtOnceFor(std::chrono::milliseconds duration) {
  QElapsedTimer total;
  total.start();
  while (total.durationElapsed() < duration) {
    if (!returnsAtOnce([] { QCoreApplication::processEvents(); })) {
      return false;
    }
    QThread::msleep(1);
  }
  return true;
}

// The reads of readUntil().
struct Reads {
  std::atomic_int all = 0;
  // With the preview "Locked".
  std::atomic_int locked = 0;
};

// Reads `bytes` with PdfFormat, as the second pass does, until `stop`, with a
// pause of 200 µs after each read.
void readUntil(const std::atomic_bool &stop, const QByteArray &bytes,
               Reads &reads) {
  const PdfFormat format;
  const std::atomic_bool cancelled = false;
  while (!stop.load()) {
    QBuffer file;
    file.setData(bytes);
    if (!file.open(QIODevice::ReadOnly)) {
      return;
    }
    const DocumentFacts facts = format.readFacts({.fileName = u"file.pdf"_s,
                                                  .modified = {},
                                                  .file = &file,
                                                  .cancelled = &cancelled},
                                                 {});
    if (facts.preview == u"Locked"_s) {
      ++reads.locked;
    }
    ++reads.all;
    std::this_thread::sleep_for(200us);
  }
}

} // namespace

class tst_PdfFile : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  // First: the engine lives until the end of the process.
  void fileThatNeverLoadedMakesNoEngine();
  void windowStaysFreeDuringARender();
  void lockedFileLoadsAgainAfterASync();
  void scrollCancelsThePagesThatLeft();
  void wrongPasswordAsksAgain();
  void brokenFileSaysSo();
  void changedFileShowsAtTheSamePage();
  void closeDuringALoadLeavesNothing();
  void largePageStaysUnderTheLimit();
  void partOfAPageShowsItsPlace();
  void requestsOfAClosedFileDoNotDelayTheNextFile();
  void quitDuringTheSecondPassIsQuick();
  void lockedPdfDoesNotStopTheOthers();
  void newTermDropsTheOldMatches();
  void findNextGoesOverTheEnd();
  void thumbnailsDoNotStopThePages();
  void nextFileDropsTheMatchesAtOnce();
  void tenThousandMatchesAreNotMore();
  void tenThousandAndOneMatchesAreMore();
  void pagesInViewGoBeforeTheOthers();
  void linksOfAPageThatLeftDoNotCome();
  void marksOutOfViewGoAfterThePagesInView();
  void marksOfAPageThatLeftDoNotCome();
  void loadsAtOnceKeepTheirErrors();
};

void tst_PdfFile::init() { QTest::failOnWarning(); }

void tst_PdfFile::windowStaysFreeDuringARender() {
  Papers papers;
  QVERIFY(papers.isValid());
  const QByteArray book = grayPdf(300);
  const QByteArray shorterBook = grayPdf(299);
  QVERIFY(papers.put(u"book.pdf"_s, book));
  QVERIFY(papers.put(u"locked.pdf"_s, resource(u"locked.pdf"_s)));
  QVERIFY(papers.open(u"book.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  const PdfPageModel &pages = *file.pages();
  PdfImageProvider provider;
  std::unique_ptr<QQuickImageResponse> response;
  PdfSelection selection;
  selection.setFile(&file);
  PdfFinder finder;
  finder.setFile(&file);

  {
    const BusyEngine busy(book);
    QVERIFY(QTest::qWaitFor([&busy] { return busy.isRendering(); }));

    QVERIFY(returnsAtOnce([&file] { std::ignore = file.url(); }));
    QVERIFY(returnsAtOnce([&file] { std::ignore = file.state(); }));
    QVERIFY(returnsAtOnce([&file] { std::ignore = file.passwordRejected(); }));
    QVERIFY(returnsAtOnce([&file] { std::ignore = file.pageCount(); }));
    QVERIFY(returnsAtOnce([&file] { std::ignore = file.largestPage(); }));
    QVERIFY(returnsAtOnce([&file] { std::ignore = file.revision(); }));
    QVERIFY(returnsAtOnce([&file] { std::ignore = file.workspace(); }));
    QVERIFY(returnsAtOnce([&file] {
      std::ignore = file.imageSource(1, QRectF(0.5, 0.5, 0.5, 0.5), true);
    }));
    QVERIFY(returnsAtOnce([&pages] { std::ignore = pages.rowCount(); }));
    QVERIFY(returnsAtOnce([&pages] { std::ignore = pages.roleNames(); }));
    QVERIFY(returnsAtOnce([&pages] { std::ignore = pages.largestPage(); }));
    QVERIFY(returnsAtOnce([&pages] {
      std::ignore = pages.data(pages.index(0), PdfPageModel::PointSizeRole);
    }));
    // A block whose sizes did not come yet.
    QVERIFY(returnsAtOnce([&pages] {
      std::ignore = pages.data(pages.index(250), PdfPageModel::PointSizeRole);
    }));
    QVERIFY(returnsAtOnce([&pages] {
      std::ignore = pages.data(pages.index(1), PdfPageModel::LinksRole);
    }));
    QVERIFY(returnsAtOnce(
        [] { std::ignore = PdfFile::isOverLimit(QSizeF(5000, 5000)); }));
    QVERIFY(returnsAtOnce([&selection] {
      selection.select(0, QPointF(10, 10), QPointF(200, 300));
    }));
    QVERIFY(returnsAtOnce(
        [&selection] { selection.selectWord(1, QPointF(50, 50)); }));
    QVERIFY(returnsAtOnce([&selection] { std::ignore = selection.page(); }));
    QVERIFY(returnsAtOnce([&selection] { std::ignore = selection.bounds(); }));
    QVERIFY(returnsAtOnce([&selection] { std::ignore = selection.text(); }));
    QVERIFY(returnsAtOnce([&selection] { selection.copy(); }));
    QVERIFY(returnsAtOnce([&selection] { selection.clear(); }));
    QVERIFY(returnsAtOnce([&pages] {
      std::ignore = pages.data(pages.index(1), PdfPageModel::MarksRole);
    }));
    QVERIFY(returnsAtOnce([&pages] {
      std::ignore = pages.data(pages.index(1), PdfPageModel::ThumbnailRole);
    }));
    QVERIFY(
        returnsAtOnce([&file] { std::ignore = file.outline()->rowCount(); }));
    QVERIFY(returnsAtOnce([&file] { file.setShownPages(1, 2); }));
    QVERIFY(returnsAtOnce([&file] { file.dropPage(3); }));
    QVERIFY(returnsAtOnce([&finder] { finder.setFromPage(3); }));
    QVERIFY(returnsAtOnce([&finder] { finder.setTerm(u"page"_s); }));
    QVERIFY(returnsAtOnce([&finder] { finder.next(); }));
    QVERIFY(returnsAtOnce([&finder] { finder.previous(); }));
    QVERIFY(returnsAtOnce([&finder] {
      std::ignore = finder.count();
      std::ignore = finder.current();
      std::ignore = finder.running();
      std::ignore = finder.limited();
      std::ignore = finder.currentPage();
      std::ignore = finder.currentRect();
    }));
    QVERIFY(returnsAtOnce([&provider, &file, &response] {
      response.reset(provider.requestImageResponse(
          idOf(file.imageSource(2, {}, false)), QSize(600, 850)));
    }));
    QVERIFY(response);
    QVERIFY(returnsAtOnce([&response] { response->cancel(); }));
    QVERIFY(returnsAtOnce([] {
      PdfFile other;
      other.classBegin();
      other.componentComplete();
    }));
    // A sync changes the open file: a read, then a load.
    QVERIFY(papers.put(u"book.pdf"_s, shorterBook));
    QVERIFY(returnsAtOnce([&papers] {
      papers.workspace().afterSync(
          QUuid::fromString(papers.workspace().repositoryId()),
          {u"book.pdf"_s});
    }));
    QVERIFY(eventsReturnAtOnceFor(200ms));
    QVERIFY(busy.isRendering());
  }
  QTRY_COMPARE(file.pageCount(), 299);
  papers.workspace().setDocumentPath(u"locked.pdf"_s);
  QTRY_COMPARE(file.state(), PdfFile::State::NeedsPassword);

  {
    const BusyEngine busy(book);
    QVERIFY(QTest::qWaitFor([&busy] { return busy.isRendering(); }));

    QVERIFY(returnsAtOnce([&file] { file.unlock(u"secret"_s); }));
    QVERIFY(returnsAtOnce([&papers] {
      auto other = std::make_unique<PdfFile>();
      other->setWorkspace(&papers.workspace());
      other.reset();
    }));
    QVERIFY(eventsReturnAtOnceFor(100ms));
    QVERIFY(busy.isRendering());
  }
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
}

void tst_PdfFile::lockedFileLoadsAgainAfterASync() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"locked.pdf"_s, resource(u"locked.pdf"_s)));
  QVERIFY(papers.open(u"locked.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::NeedsPassword);
  file.unlock(u"secret"_s);
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  QCOMPARE(file.pageCount(), 3);
  QList<PdfFile::State> states;
  connect(&file, &PdfFile::stateChanged, &file,
          [&states, &file] { states.append(file.state()); });

  QVERIFY(papers.sync(u"locked.pdf"_s, resource(u"locked-one-page.pdf"_s)));

  QTRY_COMPARE(file.pageCount(), 1);
  QCOMPARE(file.state(), PdfFile::State::Ready);
  QVERIFY(!states.contains(PdfFile::State::NeedsPassword));
}

void tst_PdfFile::scrollCancelsThePagesThatLeft() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"book.pdf"_s, grayPdf(400)));
  QVERIFY(papers.open(u"book.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfImageProvider provider;
  std::vector<std::unique_ptr<QQuickImageResponse>> responses;
  int finished = 0;
  {
    const EngineHold hold;
    for (int page = 0; page < 400; ++page) {
      responses.emplace_back(provider.requestImageResponse(
          idOf(file.imageSource(page, {}, false)), QSize(300, 425)));
      QVERIFY(responses.back());
      connect(responses.back().get(), &QQuickImageResponse::finished,
              responses.back().get(), [&finished] { ++finished; });
    }

    // The view went to the last page, and the others left.
    for (auto response = responses.begin(); response != responses.end() - 1;
         ++response) {
      (*response)->cancel();
    }
  }

  QTRY_COMPARE(finished, 400);
  for (std::size_t page = 0; page + 1 < responses.size(); ++page) {
    const std::unique_ptr<QQuickTextureFactory> image(
        responses[page]->textureFactory());
    QVERIFY2(!image, qPrintable(u"Page %1 was drawn"_s.arg(page)));
  }
  const std::unique_ptr<QQuickTextureFactory> last(
      responses.back()->textureFactory());
  QVERIFY(last);
  QVERIFY(!last->image().isNull());
}

void tst_PdfFile::wrongPasswordAsksAgain() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"locked.pdf"_s, resource(u"locked.pdf"_s)));
  QVERIFY(papers.open(u"locked.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::NeedsPassword);
  QVERIFY(!file.passwordRejected());

  file.unlock(u"wrong"_s);

  QTRY_VERIFY(file.passwordRejected());
  QCOMPARE(file.state(), PdfFile::State::NeedsPassword);
  file.unlock(u"secret"_s);
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  QVERIFY(!file.passwordRejected());
  QCOMPARE(file.pageCount(), 3);
}

void tst_PdfFile::brokenFileSaysSo() {
  Papers papers;
  QVERIFY(papers.isValid());
  const QByteArray whole = grayPdf(3);
  QVERIFY(papers.put(u"cut.pdf"_s, whole.first(whole.size() / 2)));
  QVERIFY(papers.open(u"cut.pdf"_s));
  PdfFile file;

  file.setWorkspace(&papers.workspace());

  QTRY_COMPARE(file.state(), PdfFile::State::Broken);
  QCOMPARE(file.pageCount(), 0);
}

void tst_PdfFile::changedFileShowsAtTheSamePage() {
  const auto withSecondPage = [](const QColor &color) {
    return pdfOf(3, QPageSize(QPageSize::A4), [color](int page) {
      return page == 1 ? color : QColor(Qt::white);
    });
  };
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"book.pdf"_s, withSecondPage(Qt::red)));
  QVERIFY(papers.open(u"book.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfImageProvider provider;
  const QUrl before = file.imageSource(1, {}, false);
  const Answer red = answerOf(provider, before, QSize(60, 85));
  QVERIFY2(red.error.isEmpty(), qPrintable(red.error));
  QVERIFY(isNear(centerOf(red.image), Qt::red));
  QSignalSpy resets(file.pages(), &QAbstractItemModel::modelReset);
  QList<PdfFile::State> states;
  connect(&file, &PdfFile::stateChanged, &file,
          [&states, &file] { states.append(file.state()); });

  QVERIFY(papers.sync(u"book.pdf"_s, withSecondPage(Qt::blue)));

  QTRY_VERIFY(file.imageSource(1, {}, false) != before);
  const Answer blue =
      answerOf(provider, file.imageSource(1, {}, false), QSize(60, 85));
  QVERIFY2(blue.error.isEmpty(), qPrintable(blue.error));
  QVERIFY(isNear(centerOf(blue.image), Qt::blue));
  QCOMPARE(file.pages()->rowCount(), 3);
  QCOMPARE(resets.count(), 0);
  QVERIFY(states.isEmpty());
}

void tst_PdfFile::closeDuringALoadLeavesNothing() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"book.pdf"_s, grayPdf(3)));
  QVERIFY(papers.open(u"book.pdf"_s));
  PdfImageProvider provider;
  auto file = std::make_unique<PdfFile>();
  file->setWorkspace(&papers.workspace());
  QTRY_COMPARE(file->state(), PdfFile::State::Ready);
  const QUrl source = file->imageSource(0, {}, false);
  {
    const EngineHold hold;
    QSignalSpy reads(&papers.workspace(), &Workspace::documentChanged);
    QVERIFY(papers.sync(u"book.pdf"_s, grayPdf(2)));
    QVERIFY(reads.wait());
    // The load of the changed file waits for the engine.
    QVERIFY(workerIsIdle(papers.workspace()));

    file.reset();
  }

  QVERIFY(engineIsIdle());
  const Answer answer = answerOf(provider, source, QSize(60, 85));
  QVERIFY(answer.finished);
  QVERIFY(answer.image.isNull());
  QVERIFY(!answer.error.isEmpty());
}

void tst_PdfFile::largePageStaysUnderTheLimit() {
  constexpr qint64 eightMebipixels = qint64{8} * 1024 * 1024;
  const auto withinTheLimit = [](QSize size) {
    return !size.isEmpty() && size.width() <= 4096 && size.height() <= 4096 &&
           qint64{size.width()} * size.height() <= eightMebipixels;
  };
  Papers papers;
  QVERIFY(papers.isValid());
  // A plan of 3 × 2 m.
  QVERIFY(
      papers.put(u"plan.pdf"_s,
                 pdfOf(1, QPageSize(QSizeF(3000, 2000), QPageSize::Millimeter),
                       [](int) { return QColor(Qt::white); })));
  QVERIFY(papers.open(u"plan.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  const QSizeF points = file.largestPage();
  QVERIFY(points.width() > 8000);
  PdfImageProvider provider;
  // At 500%, with two pixels of the device for each pixel.
  const QSize asked = (points * 10).toSize();
  const QRectF part(0.4, 0.4, 0.1, 0.1);

  const Answer whole =
      answerOf(provider, file.imageSource(0, {}, false), asked);
  const Answer detail = answerOf(provider, file.imageSource(0, part, false),
                                 (QSizeF(asked) * 0.1).toSize());

  QVERIFY2(whole.error.isEmpty(), qPrintable(whole.error));
  const QSize wholeSize = whole.image.size();
  QVERIFY2(
      withinTheLimit(wholeSize),
      qPrintable(u"%1 × %2"_s.arg(wholeSize.width()).arg(wholeSize.height())));
  QVERIFY(qAbs((wholeSize.width() * points.height() / points.width()) -
               wholeSize.height()) <= 1);
  QVERIFY2(detail.error.isEmpty(), qPrintable(detail.error));
  const QSize detailSize = detail.image.size();
  QVERIFY2(withinTheLimit(detailSize),
           qPrintable(
               u"%1 × %2"_s.arg(detailSize.width()).arg(detailSize.height())));
}

void tst_PdfFile::fileThatNeverLoadedMakesNoEngine() {
  if (PdfEngine::existing() != nullptr) {
    QSKIP("A test before this one made the engine.");
  }
  auto file = std::make_unique<PdfFile>();

  file.reset();

  QVERIFY(PdfEngine::existing() == nullptr);
}

void tst_PdfFile::partOfAPageShowsItsPlace() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"marks.pdf"_s, resource(u"marks.pdf"_s)));
  QVERIFY(papers.open(u"marks.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfImageProvider provider;

  // At 2 pixels for each point, from (150, 200) points of a page of 300 × 400.
  const Answer upright =
      answerOf(provider, file.imageSource(0, QRectF(0.5, 0.5, 0.5, 0.5), false),
               QSize(300, 400));
  // The same page turned a quarter: 400 × 300 points, from (0, 150).
  const Answer turned =
      answerOf(provider, file.imageSource(1, QRectF(0, 0.5, 0.5, 0.5), false),
               QSize(400, 300));

  QVERIFY2(upright.error.isEmpty(), qPrintable(upright.error));
  QVERIFY2(turned.error.isEmpty(), qPrintable(turned.error));
  // The square is at 200 to 260 and 300 to 360 points of the upright page,
  // from its top left, and at 40 to 100 and 200 to 260 of the turned one.
  QCOMPARE(redBoxOf(upright.image), QRect(100, 200, 120, 120));
  QCOMPARE(redBoxOf(turned.image), QRect(80, 100, 120, 120));
}

void tst_PdfFile::requestsOfAClosedFileDoNotDelayTheNextFile() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"book.pdf"_s, grayPdf(3)));
  QVERIFY(papers.open(u"book.pdf"_s));
  auto closed = std::make_unique<PdfFile>();
  closed->setWorkspace(&papers.workspace());
  PdfFile next;
  next.setWorkspace(&papers.workspace());
  QTRY_COMPARE(closed->state(), PdfFile::State::Ready);
  QTRY_COMPARE(next.state(), PdfFile::State::Ready);
  const QUrl gone = closed->imageSource(0, {}, false);
  closed.reset();
  PdfImageProvider provider;
  std::vector<std::unique_ptr<QQuickImageResponse>> left;
  std::unique_ptr<QQuickImageResponse> page;
  QElapsedTimer timer;
  std::optional<qint64> drawnAfter;
  {
    const EngineHold hold;
    for (int request = 0; request < 400; ++request) {
      left.emplace_back(
          provider.requestImageResponse(idOf(gone), QSize(60, 85)));
    }
    page.reset(provider.requestImageResponse(
        idOf(next.imageSource(0, {}, false)), QSize(60, 85)));
    QVERIFY(page);
    connect(page.get(), &QQuickImageResponse::finished, page.get(),
            [&drawnAfter, &timer] { drawnAfter = timer.elapsed(); });

    timer.start();
  }

  QTRY_VERIFY(drawnAfter.has_value());
  // Measured on 2026-12-17: 614 ms with a pause after each task, 15 ms with no
  // pause after a task of a closed file.
  QVERIFY2(*drawnAfter < 200, qPrintable(u"%1 ms"_s.arg(*drawnAfter)));
}

void tst_PdfFile::quitDuringTheSecondPassIsQuick() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"book.pdf"_s, grayPdf(500)));
  QVERIFY(papers.start());
  QTRY_COMPARE(papers.workspace().pendingFiles(), 1);
  // The read of the book is in its pages: it takes 500 pauses of 1 ms.
  QTest::qWait(50);
  QElapsedTimer timer;
  timer.start();

  papers.close();
  QThreadPool::globalInstance()->waitForDone();

  QVERIFY2(timer.elapsed() < 100, qPrintable(u"%1 ms"_s.arg(timer.elapsed())));
}

void tst_PdfFile::lockedPdfDoesNotStopTheOthers() {
  Papers papers;
  QVERIFY(papers.isValid());
  // The pass reads the files in the order of their paths.
  QVERIFY(papers.put(u"a locked.pdf"_s, resource(u"locked.pdf"_s)));
  QVERIFY(papers.put(u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  QVERIFY(papers.start());
  Workspace &workspace = papers.workspace();
  QTRY_COMPARE(hitsOf(workspace, u"quarter"_s), 1);
  QTRY_COMPARE(workspace.pendingFiles(), 0);
  QSignalSpy pending(&workspace, &Workspace::pendingFilesChanged);

  workspace.refresh();
  QVERIFY(workerIsIdle(workspace));

  QCOMPARE(previewOf(workspace, u"a locked.pdf"_s), u"Locked"_s);
  QVERIFY(workerIsIdle(workspace));
  QCOMPARE(pending.count(), 0);
}

void tst_PdfFile::newTermDropsTheOldMatches() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  QVERIFY(papers.open(u"outline.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfFinder finder;
  finder.setFile(&file);
  {
    const EngineHold hold;
    finder.setTerm(u"page"_s);

    finder.setTerm(u"THIRD"_s);
  }

  QTRY_VERIFY(!finder.running());
  QVERIFY(engineIsIdle());
  // "Go to the third page", "Third page", "Middle of the third page" and
  // "Bottom of the third page".
  QCOMPARE(finder.count(), 4);
  QCOMPARE(finder.current(), 0);
  QCOMPARE(finder.currentPage(), 0);
}

void tst_PdfFile::findNextGoesOverTheEnd() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  QVERIFY(papers.open(u"outline.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfFinder finder;
  finder.setFile(&file);
  finder.setTerm(u"third"_s);
  QTRY_VERIFY(!finder.running());
  QCOMPARE(finder.count(), 4);
  for (int match = 0; match < 3; ++match) {
    finder.next();
  }
  QCOMPARE(finder.current(), 3);
  QCOMPARE(finder.currentPage(), 2);
  QSignalSpy moved(&finder, &PdfFinder::placeChanged);

  finder.next();

  QCOMPARE(finder.current(), 0);
  QCOMPARE(finder.currentPage(), 0);
  QVERIFY(moved.wait());
  QVERIFY(!finder.currentRect().isEmpty());
  finder.previous();
  QCOMPARE(finder.current(), 3);
}

void tst_PdfFile::thumbnailsDoNotStopThePages() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"book.pdf"_s, grayPdf(500)));
  QVERIFY(papers.open(u"book.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  const PdfPageModel &pages = *file.pages();
  PdfImageProvider provider;
  std::vector<std::unique_ptr<QQuickImageResponse>> thumbnails;
  std::unique_ptr<QQuickImageResponse> page;
  int thumbnailsDrawn = 0;
  std::optional<int> drawnBeforeThePage;
  {
    const EngineHold hold;
    for (int row = 0; row < 500; ++row) {
      const QUrl source =
          pages.data(pages.index(row), PdfPageModel::ThumbnailRole).toUrl();
      thumbnails.emplace_back(
          provider.requestImageResponse(idOf(source), QSize(120, 170)));
      QVERIFY(thumbnails.back());
      connect(thumbnails.back().get(), &QQuickImageResponse::finished,
              thumbnails.back().get(),
              [&thumbnailsDrawn] { ++thumbnailsDrawn; });
    }

    // The page in view.
    page.reset(provider.requestImageResponse(
        idOf(file.imageSource(400, {}, false)), QSize(600, 850)));
    QVERIFY(page);
    connect(page.get(), &QQuickImageResponse::finished, page.get(),
            [&thumbnailsDrawn, &drawnBeforeThePage] {
              drawnBeforeThePage = thumbnailsDrawn;
            });
  }

  QTRY_VERIFY(drawnBeforeThePage.has_value());
  QCOMPARE(*drawnBeforeThePage, 0);
  QTRY_COMPARE(thumbnailsDrawn, 500);
}

void tst_PdfFile::nextFileDropsTheMatchesAtOnce() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  QVERIFY(papers.put(u"book.pdf"_s, grayPdf(3)));
  QVERIFY(papers.open(u"outline.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfFinder finder;
  finder.setFile(&file);
  finder.setTerm(u"third"_s);
  QTRY_VERIFY(!finder.running());
  QCOMPARE(finder.count(), 4);
  PdfSelection selection;
  selection.setFile(&file);
  // "First page", with its baseline 60 points from the top.
  selection.selectWord(0, QPointF(50, 56));
  QTRY_VERIFY(!selection.text().isEmpty());

  // The load of the next file waits.
  const EngineHold hold;
  papers.workspace().setDocumentPath(u"book.pdf"_s);

  QTRY_COMPARE(file.pageCount(), 0);
  QCOMPARE(finder.count(), 0);
  QVERIFY(selection.text().isEmpty());
}

void tst_PdfFile::tenThousandMatchesAreNotMore() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"letters.pdf"_s, resource(u"letters.pdf"_s)));
  QVERIFY(papers.open(u"letters.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfFinder finder;
  finder.setFile(&file);

  finder.setTerm(u"a"_s);

  QTRY_VERIFY(!finder.running());
  QCOMPARE(finder.count(), PdfFinder::maxMatches);
  QVERIFY(!finder.limited());
}

void tst_PdfFile::pagesInViewGoBeforeTheOthers() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"book.pdf"_s, grayPdf(50)));
  QVERIFY(papers.open(u"book.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  const PdfPageModel &pages = *file.pages();
  PdfImageProvider provider;
  QStringList done;
  connect(&pages, &PdfPageModel::dataChanged, &pages,
          [&done](const QModelIndex &, const QModelIndex &,
                  const QList<int> &roles) {
            if (roles.contains(PdfPageModel::LinksRole)) {
              done.append(u"links of 41"_s);
            }
          });
  std::unique_ptr<QQuickImageResponse> below;
  std::unique_ptr<QQuickImageResponse> shown;
  file.setShownPages(10, 12);
  {
    const EngineHold hold;
    // The cache buffer of the view asks before the page in view.
    below.reset(provider.requestImageResponse(
        idOf(file.imageSource(40, {}, false)), QSize(60, 85)));
    std::ignore = pages.data(pages.index(41), PdfPageModel::LinksRole);
    QCoreApplication::processEvents();
    shown.reset(provider.requestImageResponse(
        idOf(file.imageSource(11, {}, false)), QSize(60, 85)));
    QVERIFY(below && shown);
    connect(below.get(), &QQuickImageResponse::finished, below.get(),
            [&done] { done.append(u"image of 40"_s); });
    connect(shown.get(), &QQuickImageResponse::finished, shown.get(),
            [&done] { done.append(u"image of 11"_s); });
  }

  QTRY_COMPARE(done.size(), 3);
  QCOMPARE(done.constFirst(), u"image of 11"_s);
}

void tst_PdfFile::linksOfAPageThatLeftDoNotCome() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  QVERIFY(papers.open(u"outline.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  const PdfPageModel &pages = *file.pages();
  QSignalSpy changed(&pages, &PdfPageModel::dataChanged);
  {
    const EngineHold hold;
    std::ignore = pages.data(pages.index(0), PdfPageModel::LinksRole);
    QCoreApplication::processEvents();

    file.dropPage(0);
  }

  QVERIFY(engineIsIdle());
  QCOMPARE(changed.count(), 0);
  // A new view of the page asks again.
  QTRY_COMPARE(pages.data(pages.index(0), PdfPageModel::LinksRole)
                   .value<QList<PdfLinkArea>>()
                   .size(),
               2);
}

void tst_PdfFile::loadsAtOnceKeepTheirErrors() {
  const QByteArray locked = resource(u"locked.pdf"_s);
  const QByteArray whole = grayPdf(3);
  const QByteArray broken = whole.first(whole.size() / 2);
  QVERIFY(!locked.isEmpty());
  std::atomic_bool stop = false;
  Reads reads;
  // The second pass reads broken files. Four readers with a pause: with one
  // reader, none of 13,000 loads of the engine got the error of a read
  // (2026-12-18).
  std::array<std::thread, 4> passes;
  for (std::thread &pass : passes) {
    pass = std::thread(
        [&stop, &broken, &reads] { readUntil(stop, broken, reads); });
  }
  // A view opens a locked file again and again.
  const PdfFile view;
  int loads = 0;
  int notLocked = 0;
  QElapsedTimer timer;
  timer.start();
  while (timer.durationElapsed() < 1s) {
    QFuture<PdfOpened> opened = PdfEngine::instance()->load(
        view.number(), {.bytes = locked, .url = {}, .password = {}});
    opened.waitForFinished();
    if (opened.result().status != PdfOpened::Status::NeedsPassword) {
      ++notLocked;
    }
    ++loads;
  }
  stop = true;
  for (std::thread &pass : passes) {
    pass.join();
  }

  QVERIFY2(notLocked == 0 && reads.locked == 0,
           qPrintable(
               u"%1 of %2 loads of the locked file were not locked, "
               u"%3 of %4 reads of the broken file were locked"_s.arg(notLocked)
                   .arg(loads)
                   .arg(reads.locked.load())
                   .arg(reads.all.load())));
}

void tst_PdfFile::tenThousandAndOneMatchesAreMore() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"letters.pdf"_s, resource(u"letters-and-one.pdf"_s)));
  QVERIFY(papers.open(u"letters.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfFinder finder;
  finder.setFile(&file);

  finder.setTerm(u"a"_s);

  QTRY_VERIFY(!finder.running());
  QCOMPARE(finder.count(), PdfFinder::maxMatches);
  QVERIFY(finder.limited());
}

void tst_PdfFile::marksOutOfViewGoAfterThePagesInView() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  QVERIFY(papers.open(u"outline.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfFinder finder;
  finder.setFile(&file);
  // Three matches on page 3.
  finder.setTerm(u"third"_s);
  QTRY_VERIFY(!finder.running());
  QVERIFY(engineIsIdle());
  const PdfPageModel &pages = *file.pages();
  PdfImageProvider provider;
  QStringList done;
  connect(&pages, &PdfPageModel::dataChanged, &pages,
          [&done](const QModelIndex &first, const QModelIndex &,
                  const QList<int> &roles) {
            if (first.row() == 2 && roles.contains(PdfPageModel::MarksRole)) {
              done.append(u"marks of 2"_s);
            }
          });
  std::unique_ptr<QQuickImageResponse> shown;
  file.setShownPages(0, 0);
  {
    const EngineHold hold;
    std::ignore = pages.data(pages.index(2), PdfPageModel::MarksRole);
    QCoreApplication::processEvents();
    shown.reset(provider.requestImageResponse(
        idOf(file.imageSource(0, {}, false)), QSize(60, 80)));
    QVERIFY(shown);
    connect(shown.get(), &QQuickImageResponse::finished, shown.get(),
            [&done] { done.append(u"image of 0"_s); });
  }

  QTRY_COMPARE(done.size(), 2);
  QCOMPARE(done.constFirst(), u"image of 0"_s);
}

void tst_PdfFile::marksOfAPageThatLeftDoNotCome() {
  Papers papers;
  QVERIFY(papers.isValid());
  QVERIFY(papers.put(u"outline.pdf"_s, resource(u"outline.pdf"_s)));
  QVERIFY(papers.open(u"outline.pdf"_s));
  PdfFile file;
  file.setWorkspace(&papers.workspace());
  QTRY_COMPARE(file.state(), PdfFile::State::Ready);
  PdfFinder finder;
  finder.setFile(&file);
  finder.setTerm(u"third"_s);
  QTRY_VERIFY(!finder.running());
  QVERIFY(engineIsIdle());
  const PdfPageModel &pages = *file.pages();
  int marksCame = 0;
  connect(&pages, &PdfPageModel::dataChanged, &pages,
          [&marksCame](const QModelIndex &first, const QModelIndex &,
                       const QList<int> &roles) {
            if (first.row() == 2 && roles.contains(PdfPageModel::MarksRole)) {
              ++marksCame;
            }
          });
  {
    const EngineHold hold;
    std::ignore = pages.data(pages.index(2), PdfPageModel::MarksRole);
    QCoreApplication::processEvents();

    file.dropPage(2);
  }

  QVERIFY(engineIsIdle());
  QCOMPARE(marksCame, 0);
  // A new view of the page asks again.
  QTRY_COMPARE(pages.data(pages.index(2), PdfPageModel::MarksRole)
                   .value<QList<PdfMark>>()
                   .size(),
               3);
}

QTEST_MAIN(tst_PdfFile)
#include "tst_pdffile.moc"
