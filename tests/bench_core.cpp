// Not a test of the gate: prints the measures of step 33 of phase 10. Run it
// by hand on a release build. With the argument `large`, it measures only the
// scan of a note of 200 MB, as on the emulator. With the argument `import`, it
// measures only the import of a file of 1 GB. With the argument `csv`, it
// measures only a table of 100,000 rows with 12 columns. With the argument
// `pdf`, it measures only the PDF files of phase 16.

#include "appdata.h"
#include "apppaths.h"
#include "appwindow.h"
#include "benchrepository.h"
#ifdef QTZETTEL_FORMAT_CSV
#include "csvformat.h"
#include "csvsession.h"
#include "csvtablemodel.h"
#endif
#include "documentindex.h"
#include "gitlibrary.h"
#include "importer.h"
#include "notedocumentmodel.h"
#include "noteformats.h"
#include "notesession.h"
#include "repository.h"
#include "repositoryregistry.h"
#include "searchquery.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QApplication>
#include <QBuffer>
#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QIODevice>
#include <QList>
#include <QMetaObject>
#include <QModelIndex>
#include <QObject>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPointer>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <expected>
#include <functional>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>

#ifdef Q_OS_MACOS
#include <mach/mach.h>
#endif

using namespace Qt::StringLiterals;

namespace {

constexpr quint64 seed = 20261212;
constexpr int runs = 50;
constexpr int waitMs = 600000;

void report(const QString &measure, const QString &value) {
  qInfo().noquote() << u"bench: %1: %2"_s.arg(measure, value);
}

QString milliseconds(double value, int decimals = 1) {
  return u"%1 ms"_s.arg(value, 0, 'f', decimals);
}

double elapsedMs(QElapsedTimer timer) {
  return static_cast<double>(timer.nsecsElapsed()) / 1e6;
}

// The median and the 95th percentile of `times`.
QString spread(const QList<double> &measured, int decimals = 1) {
  QList<double> times = measured;
  std::ranges::sort(times);
  const auto percentile = [&times](double share) {
    const auto index = static_cast<qsizetype>(
        std::ceil(share * static_cast<double>(times.size())) - 1);
    return times.at(std::clamp<qsizetype>(index, 0, times.size() - 1));
  };
  return u"median %1, 95th percentile %2"_s.arg(
      milliseconds(percentile(0.5), decimals),
      milliseconds(percentile(0.95), decimals));
}

// A data folder with one repository.
class BenchData {
public:
  BenchData() {
    if (auto created = m_data.addRepository(u"Bench"_s)) {
      m_repository = *std::move(created);
    }
  }

  [[nodiscard]] bool isValid() const { return m_repository.has_value(); }
  [[nodiscard]] const AppData &data() const { return m_data; }
  [[nodiscard]] QString path() const { return m_data.path(); }
  [[nodiscard]] QString root() const {
    return QDir(m_data.path()).filePath(AppPaths::repository(m_repository->id));
  }

  [[nodiscard]] std::expected<DocumentIndex, QString> openIndex() const {
    return DocumentIndex::open(AppPaths(m_data.path()), *m_repository,
                               noteFormats(),
                               [] { return QDateTime::currentDateTime(); });
  }

private:
  AppData m_data;
  std::optional<Repository> m_repository;
};

bool timedScan(DocumentIndex &index, const QString &measure) {
  QElapsedTimer timer;
  timer.start();
  const auto scanned = index.scan();
  report(measure, milliseconds(elapsedMs(timer)));
  if (!scanned) {
    report(u"error"_s, scanned.error());
  }
  return scanned.has_value();
}

// Rewrites 10 notes with one more word and a later time.
bool changeTenNotes(const QString &root) {
  const QDateTime later(QDate(2026, 6, 1), QTime(8, 0));
  for (int note = 0; note < 10; ++note) {
    const QString path = root + u"/f%1/Note %2.md"_s.arg(note % 10).arg(note);
    QFile file(path);
    if (!file.open(QIODevice::Append) || file.write(" changed\n") < 0) {
      return false;
    }
    file.close();
    if (!file.open(QIODevice::ReadWrite) ||
        !file.setFileTime(later, QFileDevice::FileModificationTime)) {
      return false;
    }
  }
  return true;
}

void measureSearch(const DocumentIndex &index, const BenchWords &words) {
  const QString common = QString::fromLatin1(words.word(0));
  const QString second = QString::fromLatin1(words.word(1));
  const QString rare = QString::fromLatin1(words.word(2500));
  const QString rarer = QString::fromLatin1(words.word(2900));
  const std::array queries{
      std::pair(u"two words"_s, common + u' ' + second),
      std::pair(u"OR"_s, rare + u" OR "_s + rarer),
      std::pair(u"exclusion"_s, second + u" -"_s + rare),
      std::pair(u"prefix"_s, QString::fromLatin1(words.word(5).left(3)) + u'*'),
      std::pair(u"tag"_s, u"#t7"_s),
      std::pair(u"word in every note"_s, common),
  };
  QList<double> times;
  times.reserve(runs);
  for (const auto &[form, text] : queries) {
    const auto query = SearchQuery::parse(text);
    if (!query) {
      report(form, query.error());
      continue;
    }
    times.clear();
    qsizetype hits = 0;
    for (int run = 0; run < runs; ++run) {
      QElapsedTimer timer;
      timer.start();
      const auto results = index.search(*query, {}, {}, {});
      times.append(elapsedMs(timer));
      hits = results ? results->size() : -1;
    }
    report(u"search, %1 (%2, %3 hits)"_s.arg(form, text).arg(hits),
           spread(times));
  }
}

void measureList(const DocumentIndex &index) {
  constexpr std::array keys{
      std::pair(SortKey::Title, "title"),
      std::pair(SortKey::Modified, "modified"),
      std::pair(SortKey::Created, "created"),
      std::pair(SortKey::Words, "words"),
      std::pair(SortKey::FileName, "file name"),
      std::pair(SortKey::OpenCount, "open count"),
  };
  QList<double> times;
  times.reserve(runs);
  for (const auto &[key, name] : keys) {
    times.clear();
    for (int run = 0; run < runs; ++run) {
      QElapsedTimer timer;
      timer.start();
      std::ignore = index.documentsIn(u"f3"_s, {.key = key}, {});
      times.append(elapsedMs(timer));
    }
    report(u"list of a folder of 1,000 notes, by %1"_s.arg(
               QString::fromLatin1(name)),
           spread(times));
  }
}

bool measureCore(const BenchData &data, const BenchWords &words) {
  auto index = data.openIndex();
  if (!index) {
    report(u"error"_s, index.error());
    return false;
  }
  if (!timedScan(*index, u"first scan of 10,000 notes"_s) ||
      !timedScan(*index, u"scan again with no change"_s) ||
      !changeTenNotes(data.root()) ||
      !timedScan(*index, u"scan again after a change of 10 notes"_s)) {
    return false;
  }
  measureSearch(*index, words);
  measureList(*index);
  return true;
}

bool waitFrame(QQuickWindow *window) {
  QSignalSpy frames(window, &QQuickWindow::frameSwapped);
  window->update();
  return frames.wait(waitMs);
}

// Opens the note of 5 MB: in the view model, then in the editor of the main
// window, and types keys there.
bool measureLargeNote(const BenchData &data) {
  {
    Workspace workspace(data.path(), noteFormats(),
                        [] { return QDateTime::currentDateTime(); });
    NoteSession session;
    session.setWorkspace(&workspace);
    NoteDocumentModel model;
    model.setSession(&session);
    model.setShown(true);
    QSignalSpy rebuilt(&model, &NoteDocumentModel::rowsRebuilt);
    if (!QTest::qWaitFor(
            [&workspace] { return !workspace.repositoryId().isEmpty(); },
            waitMs)) {
      return false;
    }
    QElapsedTimer timer;
    timer.start();
    workspace.setDocumentPath(u"large.md"_s);
    if (!rebuilt.wait(waitMs)) {
      return false;
    }
    report(u"read, parse and build the view model of a note of 5 MB (%1 rows)"_s
               .arg(model.rowCount()),
           milliseconds(elapsedMs(timer)));
  }
  App app(data.data());
  QQuickWindow *window = app.load({1280, 800});
  if (window == nullptr || !QTest::qWaitForWindowExposed(window)) {
    return false;
  }
  auto *view = window->findChild<QQuickItem *>(u"markdownView"_s);
  auto *pane = window->findChild<QQuickItem *>(u"noteView"_s);
  auto *text = window->findChild<QQuickItem *>(u"editorText"_s);
  if (view == nullptr || pane == nullptr || text == nullptr ||
      !QTest::qWaitFor(
          [&app] { return !app.workspace().repositoryId().isEmpty(); },
          waitMs)) {
    return false;
  }
  app.workspace().setDocumentPath(u"large.md"_s);
  if (!QTest::qWaitFor([view] { return view->property("count").toInt() > 0; },
                       waitMs)) {
    return false;
  }
  QElapsedTimer timer;
  timer.start();
  QMetaObject::invokeMethod(pane, "setEditing", Q_ARG(bool, true));
  if (!QTest::qWaitFor(
          [text] {
            return text->hasActiveFocus() &&
                   !text->property("text").toString().isEmpty();
          },
          waitMs) ||
      !waitFrame(window)) {
    return false;
  }
  report(u"open a note of 5 MB in the editor, to the first paint"_s,
         milliseconds(elapsedMs(timer)));
  // The key itself, then the frame that shows it. The frame waits for the
  // render loop, which offscreen draws only on request.
  constexpr int typed = 20;
  QList<double> keys;
  keys.reserve(typed);
  QList<double> painted;
  painted.reserve(typed);
  const qsizetype length = text->property("text").toString().size();
  for (int key = 0; key < typed; ++key) {
    QElapsedTimer keyTimer;
    keyTimer.start();
    QTest::keyClick(window, 'a');
    keys.append(elapsedMs(keyTimer));
    if (!waitFrame(window)) {
      return false;
    }
    painted.append(elapsedMs(keyTimer));
  }
  report(u"a key in the editor in a note of 5 MB (%1 characters more)"_s.arg(
             text->property("text").toString().size() - length),
         spread(keys));
  report(u"a key in the editor in a note of 5 MB, to the next frame"_s,
         spread(painted));
  return true;
}

// The attribute rows of the sidebar of `window`.
QList<QQuickItem *> attributeRows(QQuickWindow *window) {
  QList<QQuickItem *> rows = visibleTree(window->contentItem());
  rows.removeIf([](const QQuickItem *item) {
    return item->objectName() != u"attributeRow"_s;
  });
  return rows;
}

// Measures from `trigger` until the rows of the sidebar are new and painted.
bool timedRebuild(QQuickWindow *window, const QString &measure,
                  const std::function<void()> &trigger) {
  const QList<QQuickItem *> rows = attributeRows(window);
  if (rows.isEmpty()) {
    return false;
  }
  const QPointer<QQuickItem> first = rows.constFirst();
  QElapsedTimer timer;
  timer.start();
  trigger();
  if (!QTest::qWaitFor([&first] { return first.isNull(); }, waitMs) ||
      !waitFrame(window)) {
    report(measure, u"the rows stayed"_s);
    return false;
  }
  report(measure, milliseconds(elapsedMs(timer)));
  return true;
}

// LST-07: measures from a change of `paths` until the models took it, and
// until the window painted it. The rows of the sidebar stay for a change with
// paths.
bool timedChange(QQuickWindow *window, Workspace &workspace,
                 const QString &measure, const QStringList &paths) {
  const QList<QQuickItem *> rows = attributeRows(window);
  if (rows.isEmpty()) {
    return false;
  }
  const QPointer<QQuickItem> first = rows.constFirst();
  QElapsedTimer timer;
  timer.start();
  Q_EMIT workspace.documentsChanged(paths);
  // The worker runs its tasks in order: this one ends after the loads of the
  // models.
  bool loaded = false;
  QObject context;
  workspace.binItems().then(
      &context, [&loaded](const std::expected<QList<BinItem>, QString> &) {
        loaded = true;
      });
  if (!QTest::qWaitFor([&loaded] { return loaded; }, waitMs)) {
    report(measure, u"no answer"_s);
    return false;
  }
  const double models = elapsedMs(timer);
  if (!waitFrame(window)) {
    report(measure, u"no frame"_s);
    return false;
  }
  if (first.isNull() != paths.isEmpty()) {
    report(measure, u"the rows of the sidebar did not follow the change"_s);
    return false;
  }
  report(measure, u"%1 ms, %2 ms to the next frame"_s.arg(models, 0, 'f', 1)
                      .arg(elapsedMs(timer), 0, 'f', 1));
  return true;
}

bool measureSidebar(const BenchData &data) {
  QElapsedTimer timer;
  timer.start();
  App app(data.data());
  QQuickWindow *window = app.load({1280, 800});
  if (window == nullptr ||
      !QTest::qWaitFor(
          [window] { return attributeRows(window).size() >= 1000; }, waitMs) ||
      !waitFrame(window)) {
    return false;
  }
  report(u"sidebar with %1 attribute rows, from the load of the window"_s.arg(
             attributeRows(window).size()),
         milliseconds(elapsedMs(timer)));
  Workspace &workspace = app.workspace();
  return timedRebuild(
             window, u"sidebar rebuild after a change of every document"_s,
             [&workspace] { Q_EMIT workspace.documentsChanged({}); }) &&
         timedChange(window, workspace,
                     u"each model after the save of one note"_s,
                     {u"f0/Note 0.md"_s}) &&
         timedChange(window, workspace,
                     u"each model after a change of every document"_s, {});
}

bool measureLargeScan(BenchWords &words) {
  const BenchData data;
  if (!data.isValid() ||
      !writeFile(data.root() + u"/huge.md"_s,
                 largeNote(qsizetype{200} * 1024 * 1024, words))) {
    return false;
  }
  auto index = data.openIndex();
  return index &&
         timedScan(*index, u"scan of a repository with one note of 200 MB"_s);
}

// IMP-01: the copy of a file of 1 GB into a repository, and its place.
bool measureImport() {
  constexpr qsizetype mebibyte = qsizetype{1024} * 1024;
  const QTemporaryDir source;
  const BenchData data;
  if (!source.isValid() || !data.isValid()) {
    return false;
  }
  QFile file(source.filePath(u"video.mov"_s));
  const QByteArray part(mebibyte, 'v');
  if (!file.open(QIODevice::WriteOnly)) {
    return false;
  }
  for (int written = 0; written < 1024; ++written) {
    if (file.write(part) != part.size()) {
      return false;
    }
  }
  file.close();
  QElapsedTimer timer;
  timer.start();
  Importer importer(QUrl::fromLocalFile(data.root()));
  const std::atomic_bool cancel = false;
  const auto copied = importer.copy(QUrl::fromLocalFile(file.fileName()), {},
                                    cancel, std::numeric_limits<qint64>::max());
  const auto placed = copied
                          ? importer.place(copied->temporary, copied->fileName)
                          : std::expected<QString, QString>(
                                std::unexpected(copied.error().message));
  report(u"import of a file of 1 GB"_s, milliseconds(elapsedMs(timer)));
  if (!placed) {
    report(u"error"_s, placed.error());
    return false;
  }
  return QFileInfo(QDir(data.root()).filePath(*placed)).size() == file.size();
}

#ifdef QTZETTEL_FORMAT_CSV
constexpr int tableRows = 100'000;
constexpr int tableColumns = 12;
constexpr double mebibyte = 1024.0 * 1024.0;

// The memory of the process that the system counts, in bytes, or 0.
double footprint() {
#ifdef Q_OS_MACOS
  task_vm_info_data_t info{};
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  auto *answer = reinterpret_cast<task_info_t>(&info);
  if (task_info(mach_task_self(), TASK_VM_INFO, answer, &count) !=
      KERN_SUCCESS) {
    return 0;
  }
  return static_cast<double>(info.phys_footprint);
#else
  return 0;
#endif
}

QString mebibytes(double bytes) {
  return u"%1 MB"_s.arg(bytes / mebibyte, 0, 'f', 1);
}

// A table with a header and `tableRows` rows of `tableColumns` values: about
// 10 MB.
QByteArray benchTable(BenchWords &words) {
  QByteArray table;
  for (int column = 0; column < tableColumns; ++column) {
    table += (column == 0 ? "" : ",") + QByteArray("column") +
             QByteArray::number(column + 1);
  }
  table += '\n';
  for (int row = 0; row < tableRows; ++row) {
    for (int column = 0; column < tableColumns; ++column) {
      if (column > 0) {
        table += ',';
      }
      table +=
          column % 2 == 0 ? words.next() : QByteArray::number(row * column);
    }
    table += '\n';
  }
  return table;
}

// The table in the model alone: the read, the commands and the memory.
bool measureTableModel(const QByteArray &file) {
  const double before = footprint();
  CsvTableModel model;
  QElapsedTimer timer;
  timer.start();
  model.read(file, CsvFormat{.header = CsvHeader::On});
  report(u"read of a table of 100,000 rows × 12 columns into the model"_s,
         milliseconds(elapsedMs(timer)));
  if (model.rowCount() != tableRows) {
    return false;
  }
  report(u"memory of the model with the table, over the memory before"_s,
         mebibytes(footprint() - before));
  QList<double> edits;
  edits.reserve(runs);
  QList<double> moves;
  moves.reserve(runs);
  for (int run = 0; run < runs; ++run) {
    const QModelIndex cell = model.index((run * 1999) % tableRows, run % 12);
    timer.start();
    model.setData(cell, u"edit %1"_s.arg(run));
    edits.append(elapsedMs(timer));
    timer.start();
    std::ignore = model.moveRowsDown(
        {.kind = CsvSelection::Kind::Rows, .items = {(run * 997) % 1000}}, {});
    moves.append(elapsedMs(timer));
  }
  report(u"edit of one cell in the model"_s, spread(edits, 3));
  report(u"move of one row in the model"_s, spread(moves, 3));
  constexpr int bytesRuns = 10;
  QList<double> bytes;
  bytes.reserve(bytesRuns);
  for (int run = 0; run < bytesRuns; ++run) {
    timer.start();
    if (!model.table().bytes()) {
      return false;
    }
    bytes.append(elapsedMs(timer));
  }
  report(u"bytes() of the table"_s, spread(bytes));
  constexpr int addedColumns = 20;
  QList<double> columns;
  columns.reserve(addedColumns);
  for (int added = 0; added < addedColumns; ++added) {
    timer.start();
    std::ignore = model.addColumnRight(
        {.kind = CsvSelection::Kind::Columns, .items = {added % 12}}, {});
    columns.append(elapsedMs(timer));
  }
  report(u"added column"_s, spread(columns));
  report(u"memory of the model after 20 added columns, over the memory "
         "before"_s,
         mebibytes(footprint() - before));
  return true;
}

// The table in the main window: the open, a scroll to its end, and an edit
// with its save.
bool measureTableView(const BenchData &data) {
  App app(data.data());
  QQuickWindow *window = app.load({1280, 800});
  if (window == nullptr || !QTest::qWaitForWindowExposed(window) ||
      !QTest::qWaitFor(
          [&app] { return !app.workspace().repositoryId().isEmpty(); },
          waitMs)) {
    return false;
  }
  const QString path = u"table.csv"_s;
  QElapsedTimer timer;
  timer.start();
  app.workspace().setDocumentPath(path);
  CsvSession *session = nullptr;
  if (!QTest::qWaitFor(
          [window, &session, &path] {
            session = window->findChild<CsvSession *>();
            return session != nullptr && session->path() == path &&
                   session->model()->rowCount() == tableRows;
          },
          waitMs) ||
      !waitFrame(window)) {
    return false;
  }
  report(u"open of a table of 100,000 rows × 12 columns, to the first frame "
         "with cells"_s,
         milliseconds(elapsedMs(timer)));
  auto *table = window->findChild<QQuickItem *>(u"csvTable"_s);
  if (table == nullptr) {
    return false;
  }
  timer.start();
  table->setProperty("contentY", table->property("contentHeight").toReal() -
                                     table->height());
  if (!waitFrame(window)) {
    return false;
  }
  report(u"first scroll to the end of the table, to the next frame"_s,
         milliseconds(elapsedMs(timer)));
  const QString file = QDir(data.root()).filePath(path);
  const qint64 size = QFileInfo(file).size();
  session->openCell(tableRows - 1, 0);
  session->setTyped(u"an edit of the bench"_s);
  timer.start();
  if (!session->commitCell()) {
    return false;
  }
  session->save();
  if (!QTest::qWaitFor([&file, size] { return QFileInfo(file).size() != size; },
                       waitMs)) {
    return false;
  }
  report(u"one edit of a cell with its save, to the file"_s,
         milliseconds(elapsedMs(timer)));
  timer.start();
  session->selectAll();
  if (!waitFrame(window)) {
    return false;
  }
  report(u"Select All, to the next frame"_s, milliseconds(elapsedMs(timer)));
  timer.start();
  session->copy();
  report(u"Copy of all the rows"_s, milliseconds(elapsedMs(timer)));
  timer.start();
  session->deleteRows();
  if (!waitFrame(window)) {
    return false;
  }
  report(u"Delete rows of all the rows, to the next frame"_s,
         milliseconds(elapsedMs(timer)));
  return true;
}

bool measureTable(BenchWords &words) {
  const BenchData data;
  const QByteArray file = benchTable(words);
  report(u"size of the table"_s, mebibytes(static_cast<double>(file.size())));
  return data.isValid() && measureTableModel(file) &&
         writeFile(data.root() + u"/table.csv"_s, file) &&
         measureTableView(data);
}
#endif

#ifdef QTZETTEL_FORMAT_PDF
// Runs the events until `done` gives true. QTest::qWaitFor() sleeps 10 ms
// between two passes, and a step of the find or of the second pass goes
// through the GUI thread.
template <typename Done> bool spinUntil(Done done) {
  QElapsedTimer timer;
  timer.start();
  while (!done()) {
    if (timer.elapsed() > waitMs) {
      return false;
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents);
  }
  return true;
}

// A PDF file of `pages` pages of A5 with lines of `words`, and `lastWord` on
// its last page only.
QByteArray pdfOfWords(int pages, BenchWords &words,
                      const QByteArray &lastWord) {
  constexpr int lines = 40;
  constexpr int wordsOnALine = 8;
  constexpr int lineHeight = 13;
  constexpr int margin = 36;
  QByteArray bytes;
  QBuffer buffer(&bytes);
  if (!buffer.open(QIODevice::WriteOnly)) {
    return {};
  }
  QPdfWriter writer(&buffer);
  writer.setPageSize(QPageSize(QPageSize::A5));
  // A unit of the painter is a point.
  writer.setResolution(72);
  QPainter painter(&writer);
  QByteArray text;
  for (int page = 0; page < pages; ++page) {
    if (page > 0) {
      writer.newPage();
    }
    for (int line = 0; line < lines; ++line) {
      text.resize(0);
      for (int word = 0; word < wordsOnALine; ++word) {
        text += words.next() + ' ';
      }
      painter.drawText(margin, margin + (line * lineHeight),
                       QString::fromLatin1(text));
    }
    if (page == pages - 1) {
      painter.drawText(margin, margin + (lines * lineHeight),
                       QString::fromLatin1(lastWord));
    }
  }
  return painter.end() ? bytes : QByteArray();
}

// The page `index` of the PDF view of `window`, while the column has it.
QQuickItem *pdfPageAt(const QQuickWindow *window, int index) {
  auto *list = window->findChild<QQuickItem *>(u"pdfPageList"_s);
  QQuickItem *page = nullptr;
  if (list != nullptr) {
    QMetaObject::invokeMethod(list, "itemAtIndex",
                              Q_RETURN_ARG(QQuickItem *, page),
                              Q_ARG(int, index));
  }
  return page;
}

bool pdfPageIsReady(const QQuickWindow *window, int index) {
  const QQuickItem *page = pdfPageAt(window, index);
  const auto *image = page != nullptr
                          ? page->findChild<QQuickItem *>(u"pdfPageImage"_s)
                          : nullptr;
  // Image.Ready
  return image != nullptr && image->property("status").toInt() == 1;
}

// PDF-11: from the open of the repository of `data` until the second pass read
// each PDF file, with a save of a note every 50 ms in that time. `files`
// files have `lastWord`.
bool timedPass(const BenchData &data, const QString &measure,
               const QByteArray &lastWord, int files) {
  QElapsedTimer timer;
  timer.start();
  App app(data.data());
  Workspace &workspace = app.workspace();
  bool started = false;
  double readMs = -1;
  const QObject context;
  QObject::connect(&workspace, &Workspace::pendingFilesChanged, &context,
                   [&workspace, &started, &readMs, &timer] {
                     if (workspace.pendingFiles() > 0) {
                       started = true;
                     } else if (started && readMs < 0) {
                       readMs = elapsedMs(timer);
                     }
                   });
  if (!spinUntil(
          [&workspace] { return !workspace.repositoryId().isEmpty(); })) {
    return false;
  }
  QList<double> saves;
  while (readMs < 0 && timer.elapsed() < waitMs) {
    QElapsedTimer save;
    save.start();
    const auto saved =
        saveDocument(workspace, u"note.md"_s,
                     "# Note\n\nSave " + QByteArray::number(saves.size()));
    if (!spinUntil([&saved] { return saved.isFinished(); }) ||
        !saved.result()) {
      report(u"error"_s, u"a save failed"_s);
      return false;
    }
    saves.append(elapsedMs(save));
    const qint64 next = timer.elapsed() + 50;
    std::ignore = spinUntil([&timer, &readMs, next] {
      return readMs >= 0 || timer.elapsed() >= next;
    });
  }
  const int hits = hitsOf(workspace, QString::fromLatin1(lastWord));
  report(measure, milliseconds(readMs));
  report(
      u"longest wait of a save in that time, of %1 saves"_s.arg(saves.size()),
      milliseconds(saves.isEmpty() ? 0 : *std::ranges::max_element(saves)));
  if (readMs < 0 || hits != files) {
    report(u"error"_s, u"%1 hits of the last word"_s.arg(hits));
    return false;
  }
  return true;
}

// PDF-01 and PDF-07: the PDF file of 500 pages of `data` in the view.
bool measurePdfView(const BenchData &data, const QByteArray &lastWord) {
  App app(data.data());
  QQuickWindow *window = app.load({1280, 800});
  Workspace &workspace = app.workspace();
  if (window == nullptr || !QTest::qWaitForWindowExposed(window) ||
      !QTest::qWaitFor(
          [&workspace] { return !workspace.repositoryId().isEmpty(); },
          waitMs)) {
    return false;
  }
  QElapsedTimer timer;
  timer.start();
  workspace.setDocumentPath(u"book.pdf"_s);
  if (!spinUntil([window] { return pdfPageIsReady(window, 0); }) ||
      !waitFrame(window)) {
    report(u"error"_s, u"the first page did not show"_s);
    return false;
  }
  report(u"open a PDF file of 500 pages, to its first page"_s,
         milliseconds(elapsedMs(timer)));
  auto *view = window->findChild<QQuickItem *>(u"pdfView"_s);
  auto *field = window->findChild<QQuickItem *>(u"pdfFindField"_s);
  const auto *finder = window->findChild<QObject *>(u"pdfFinder"_s);
  if (view == nullptr || field == nullptr || finder == nullptr) {
    return false;
  }
  timer.restart();
  QMetaObject::invokeMethod(view, "goToPage", Q_ARG(int, 499));
  if (!spinUntil([window] { return pdfPageIsReady(window, 499); }) ||
      !waitFrame(window)) {
    report(u"error"_s, u"the last page did not show"_s);
    return false;
  }
  report(u"go to the last page of a PDF file of 500 pages"_s,
         milliseconds(elapsedMs(timer)));
  timer.restart();
  QMetaObject::invokeMethod(view, "openFind");
  field->setProperty("text", QString::fromLatin1(lastWord));
  if (!spinUntil([finder] {
        return finder->property("count").toInt() == 1 &&
               !finder->property("running").toBool();
      })) {
    report(u"error"_s, u"the find did not end"_s);
    return false;
  }
  report(u"find through each page of a PDF file of 500 pages"_s,
         milliseconds(elapsedMs(timer)));
  return true;
}

// PDF-11: a book of 500 pages, and 100 PDF files of 100 pages.
bool measurePdf(BenchWords &words) {
  constexpr int papers = 100;
  const QByteArray lastWord = "quokkaend";
  const BenchData book;
  const BenchData library;
  if (!book.isValid() || !library.isValid()) {
    return false;
  }
  const QByteArray bookBytes = pdfOfWords(500, words, lastWord);
  const QByteArray paperBytes = pdfOfWords(100, words, lastWord);
  if (bookBytes.isEmpty() || paperBytes.isEmpty() ||
      !writeFile(book.root() + u"/book.pdf"_s, bookBytes) ||
      !writeFile(book.root() + u"/note.md"_s, "# Note\n") ||
      !writeFile(library.root() + u"/note.md"_s, "# Note\n")) {
    return false;
  }
  for (int paper = 0; paper < papers; ++paper) {
    if (!writeFile(library.root() + u"/paper %1.pdf"_s.arg(paper, 3, 10, u'0'),
                   paperBytes)) {
      return false;
    }
  }
  report(u"sizes of the PDF files"_s,
         u"%1 KiB for 500 pages, %2 KiB for 100 pages"_s
             .arg(bookBytes.size() / 1024)
             .arg(paperBytes.size() / 1024));
  return timedPass(book,
                   u"text of a PDF file of 500 pages in the index, from the "
                   u"open"_s,
                   lastWord, 1) &&
         timedPass(library,
                   u"text of 100 PDF files of 100 pages in the index, from "
                   u"the open"_s,
                   lastWord, papers) &&
         measurePdfView(book, lastWord);
}
#endif

int run(int argc, char **argv) {
  QApplication application(argc, argv);
  QQuickStyle::setStyle(u"QtUiLib"_s);
  const GitLibrary git;
  BenchWords words(seed);
  if (QCoreApplication::arguments().contains(u"import"_s)) {
    return measureImport() ? 0 : 1;
  }
#ifdef QTZETTEL_FORMAT_CSV
  if (QCoreApplication::arguments().contains(u"csv"_s)) {
    return measureTable(words) ? 0 : 1;
  }
#endif
  if (QCoreApplication::arguments().contains(u"pdf"_s)) {
#ifdef QTZETTEL_FORMAT_PDF
    return measurePdf(words) ? 0 : 1;
#else
    report(u"error"_s, u"the build has no format for PDF files"_s);
    return 1;
#endif
  }
  if (!QCoreApplication::arguments().contains(u"large"_s)) {
    const BenchData notes;
    const BenchData large;
    if (!notes.isValid() || !large.isValid() ||
        !writeBenchRepository(notes.root(), {}, words) ||
        !writeFile(large.root() + u"/large.md"_s,
                   largeNote(qsizetype{5} * 1024 * 1024, words)) ||
        !measureCore(notes, words) || !measureLargeNote(large) ||
        !measureSidebar(notes)) {
      report(u"error"_s, u"a measure failed"_s);
      return 1;
    }
  }
  if (!measureLargeScan(words)) {
    report(u"error"_s, u"the scan of 200 MB failed"_s);
    return 1;
  }
  return 0;
}

} // namespace

int main(int argc, char **argv) {
  try {
    return run(argc, argv);
  } catch (...) {
    return 1;
  }
}
