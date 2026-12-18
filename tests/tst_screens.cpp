#include "appdata.h"
#include "apppaths.h"
#include "appwindow.h"
#ifdef QTZETTEL_FORMAT_CSV
#include "csvsession.h"
#endif
#include "documentformat.h"
#include "formatregistry.h"
#include "gitlibrary.h"
#include "gitrepository.h"
#include "gittesting.h"
#include "importcontroller.h"
#include "keymanager.h"
#include "knownhosts.h"
#include "linkrouter.h"
#include "noteformats.h"
#include "notelistmodel.h"
#ifdef QTZETTEL_FORMAT_PDF
#include "pdfengine.h"
#endif
#include "repository.h"
#include "repositoryregistry.h"
#include "richtextwriter.h"
#include "sshkeys.h"
#include "sshserver.h"
#include "synccontroller.h"
#include "syncservice.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QBuffer>
#include <QByteArray>
#include <QByteArrayView>
#include <QColor>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QFile>
#include <QFileInfo>
#include <QFuture>
#include <QIODevice>
#include <QImage>
#include <QImageReader>
#include <QList>
#include <QMetaObject>
#include <QMimeData>
#include <QObject>
#include <QPointF>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QVariant>
#include <QtQuickTest/quicktest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <expected>
#include <memory>
#include <optional>
#include <semaphore>
#include <thread>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// ControlSize.Touch of QtUiLib.
constexpr int touchSize = 4;
constexpr QSize phone(360, 640);

// The look of a window: its size, the size of its controls and its scheme.
struct Look {
  const char *name = nullptr;
  QSize size;
  bool touch = false;
  bool dark = false;
};

constexpr std::array looks{
    Look{.name = "360-light", .size = {360, 640}, .touch = true, .dark = false},
    Look{.name = "360-dark", .size = {360, 640}, .touch = true, .dark = true},
    Look{
        .name = "800-light", .size = {800, 600}, .touch = false, .dark = false},
    Look{.name = "1280-light",
         .size = {1280, 800},
         .touch = false,
         .dark = false},
    Look{
        .name = "1280-dark", .size = {1280, 800}, .touch = false, .dark = true},
};

// The looks of a device with a touch screen, as on Android, wider than a phone.
constexpr std::array wideTouchLooks{
    Look{.name = "800-touch", .size = {800, 600}, .touch = true, .dark = false},
    Look{.name = "1280-touch",
         .size = {1280, 800},
         .touch = true,
         .dark = false},
};

// The look `index` of looks, then of wideTouchLooks.
const Look &lookAt(int index) {
  const auto place = static_cast<size_t>(index);
  return place < looks.size() ? looks.at(place)
                              : wideTouchLooks.at(place - looks.size());
}

// A data folder with one repository: folders, 30 notes with tags and links,
// and the note `Viewer/dialect.md` with each element of the dialect.
#ifdef QTZETTEL_FORMAT_PDF
// The bytes of the file of the resources at `path`.
QByteArray resourceBytes(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
#endif

// The remote that the repository of a fixture syncs with.
enum class Remote {
  None,
  // A bare repository in a folder.
  Folder,
  // A bare repository behind an sshd, whose hook refuses each push with the
  // text of GitHub for a file over its limit.
  Declining,
};

// The default of App.
QUrl noGitHub() { return QUrl(u"http://127.0.0.1:1"_s); }

// The rows of a refused push need the sshd of the system, which a phone and
// some machines do not have.
bool lacksSshd(Remote remote) {
  return remote == Remote::Declining &&
         !QFile::exists(QString::fromLatin1(sshd));
}

// The reads of HeldFormat wait while this is true.
std::atomic_bool &readsHeld() {
  static std::atomic_bool held{false};
  return held;
}

// The files *.held, whose second pass waits while readsHeld(): the sidebar
// counts them as files that it reads.
class HeldFormat final : public DocumentFormat {
public:
  [[nodiscard]] QString id() const override { return u"held"_s; }
  [[nodiscard]] QStringList extensions() const override { return {u"held"_s}; }
  [[nodiscard]] qint64 factsLimit() const override { return 1024; }
  [[nodiscard]] QByteArray factsVersion(const FactsContext &) const override {
    return "1"_ba;
  }
  [[nodiscard]] bool readsFactsLater() const override { return true; }
  [[nodiscard]] DocumentFacts readFacts(const FactsSource &source,
                                        const FactsContext &) const override {
    while (readsHeld().load() && !source.cancelled->load()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    DocumentFacts facts;
    facts.title = source.fileName;
    return facts;
  }
};

// The formats of the app, and HeldFormat.
std::expected<void, QString> addHeldFormat(FormatRegistry &formats,
                                           FormatViews &) {
  return formats.add(std::make_unique<HeldFormat>());
}

class Fixture {
public:
  explicit Fixture(Remote remote) {
    auto repository = m_data.addRepository(u"Notes"_s);
    if (!repository || !writeNotes(*repository) ||
        !writeDialect(m_data, *repository) ||
        (remote == Remote::Folder && !setRemote(*repository)) ||
        (remote == Remote::Declining && !setDecliningRemote(*repository))) {
      return;
    }
    m_repository = *std::move(repository);
  }

  [[nodiscard]] bool isValid() const { return m_repository.has_value(); }
  [[nodiscard]] const AppData &data() const { return m_data; }
  [[nodiscard]] const Repository &repository() const { return *m_repository; }
  // A folder out of the data folder, as the files of the user.
  [[nodiscard]] QString outside(const QString &name) const {
    return m_outside.filePath(name);
  }
  // With Remote::Declining, the key of the sync, whose secrets the store of
  // the app needs.
  [[nodiscard]] const std::optional<SshKeyPair> &key() const { return m_key; }

private:
  bool writeNotes(const Repository &repository) {
    static constexpr std::array folders{"Projects", "Journal", "Reading",
                                        "Archive/2025", ""};
    static constexpr std::array tags{"work", "home", "books", "ideas",
                                     "travel"};
    for (int number = 1; number <= 30; ++number) {
      const QString folder = QString::fromLatin1(
          folders.at(static_cast<size_t>(number) % folders.size()));
      const QString name = u"Note %1.md"_s.arg(number);
      const QByteArray tag = tags.at(static_cast<size_t>(number) % tags.size());
      const QByteArray text =
          "---\ntags: [" + tag + "]\n---\n# Note " +
          QByteArray::number(number) +
          "\n\nA few lines about this and that, with a link to [[Note " +
          QByteArray::number((number % 30) + 1) +
          "]] and one to [[dialect]]. #" + tag + "\n";
      if (!m_data.put(repository,
                      folder.isEmpty() ? name : folder + u'/' + name, text,
                      thursdayMorning().addDays(-number))) {
        return false;
      }
    }
#ifdef QTZETTEL_FORMAT_PDF
    // A PDF with an outline, one with a password and a broken one. In the
    // root folder, they push its last row out of the buffer of the list.
    if (!m_data.put(repository, u"Projects/outline.pdf"_s,
                    resourceBytes(u":/data/pdf/outline.pdf"_s)) ||
        !m_data.put(repository, u"Projects/locked.pdf"_s,
                    resourceBytes(u":/data/pdf/locked.pdf"_s)) ||
        !m_data.put(repository, u"Projects/broken.pdf"_s,
                    "%PDF-1.7\nThe rest of the file is missing.\n")) {
      return false;
    }
#endif
    // A table and an image next to the notes. The image is over a limit of
    // 1 MB.
    QImage photo(640, 480, QImage::Format_RGB32);
    photo.fill(Qt::darkCyan);
    return m_data.put(repository, u"Projects/Plan.md"_s,
                      "# Plan\n\nThe steps, see [[dialect]].\n") &&
           m_data.put(repository, u"data.csv"_s, "name,qty\napple,1\n") &&
           photo.save(m_data.filePath(repository, u"photo.png"_s));
  }

  bool setRemote(const Repository &repository) {
    const QString remote = m_remote.filePath(u"remote.git"_s);
    if (!m_remote.isValid() || !makeBareRemote(remote)) {
      return false;
    }
    auto registry =
        RepositoryRegistry::load(AppPaths(m_data.path()), noteFormats());
    SyncSettings sync;
    sync.remoteUrl = remote;
    sync.branch = u"main"_s;
    return registry && registry->setSync(repository.id, sync).has_value();
  }

  bool setDecliningRemote(const Repository &repository) {
    if (!QFile::exists(QString::fromLatin1(sshd)) || !m_outside.isValid()) {
      return false;
    }
    const QString remote = m_remote.filePath(u"declined.git"_s);
    const QString hook = remote + u"/hooks/pre-receive"_s;
    if (!m_remote.isValid() || !makeBareRemote(remote) ||
        !writeFile(hook,
                   "#!/bin/sh\n"
                   "cat >&2 <<'END'\n"
                   "error: Trace: 8c1e5fd2a3b4c6d7e8f9a0b1c2d3e4f5\n"
                   "error: See https://gh.io/lfs for more information.\n"
                   "error: File Projects/Recordings/interview-2026-03-14.mov "
                   "is 120.00 MB; this exceeds GitHub's file size limit of "
                   "100.00 MB\n"
                   "error: GH001: Large files detected. You may want to try "
                   "Git Large File Storage - https://git-lfs.github.com.\n"
                   "END\n"
                   "exit 1\n") ||
        !QFile::setPermissions(hook, QFile::ReadOwner | QFile::WriteOwner |
                                         QFile::ExeOwner)) {
      return false;
    }
    m_server = std::make_unique<SshServer>(
        QStringList{QString(testkeys::ed25519Pem.publicLine)});
    auto key = KeyManager::importKey(
        u"test"_s, QString(testkeys::ed25519Pem.privateKey),
        QString(testkeys::ed25519Pem.passphrase), thursdayMorning());
    auto registry =
        RepositoryRegistry::load(AppPaths(m_data.path()), noteFormats());
    const QString knownHosts =
        QDir(m_data.path()).filePath(AppPaths::knownHosts());
    if (!m_server->isRunning() || !key || !registry ||
        !QDir().mkpath(QFileInfo(knownHosts).absolutePath()) ||
        !writeFile(knownHosts, m_server->knownHostLine(u"ed25519"_s) +
                                   m_server->knownHostLine(u"ecdsa"_s))) {
      return false;
    }
    m_key = *std::move(key);
    SyncSettings sync;
    sync.remoteUrl = m_server->url(remote);
    sync.branch = u"main"_s;
    sync.credential = CredentialKind::Ssh;
    sync.sshKey = m_key->key.id;
    return registry->setSync(repository.id, sync).has_value() &&
           GitRepository::init(
               QDir(m_data.path())
                   .filePath(AppPaths::repository(repository.id)),
               {.url = sync.remoteUrl, .branch = sync.branch})
               .has_value();
  }

  AppData m_data;
  QTemporaryDir m_remote;
  QTemporaryDir m_outside;
  std::unique_ptr<SshServer> m_server;
  std::optional<SshKeyPair> m_key;
  std::optional<Repository> m_repository;
};

// The window of a screen, and the objects that a screen needs.
struct Screen {
  App *app;
  QQuickWindow *window;
};

template <typename T = QQuickItem>
T *named(Screen screen, const QString &name) {
  return screen.window->findChild<T *>(name);
}

// The pages of the sidebar end their transitions.
bool pagesSettle(Screen screen) {
  auto *pages = named(screen, u"pages"_s);
  return pages != nullptr &&
         QTest::qWaitFor([pages] { return !pages->property("busy").toBool(); });
}

bool openNote(Screen screen, const QString &path) {
  Workspace &workspace = screen.app->workspace();
  if (!QTest::qWaitFor(
          [&workspace] { return !workspace.repositoryId().isEmpty(); })) {
    return false;
  }
  workspace.setDocumentPath(path);
  auto *view = named(screen, u"markdownView"_s);
  const NoteSession *session = screen.app->session();
  return view != nullptr && session != nullptr &&
         QTest::qWaitFor([session, view, &path] {
           return session->path() == path &&
                  view->property("count").toInt() > 0;
         });
}

bool openDialect(Screen screen) {
  return openNote(screen, u"Viewer/dialect.md"_s);
}

// Emits the signal `request` of the sidebar, and waits for the page named
// `page`.
bool openPage(Screen screen, const char *request, const QString &page) {
  auto *sidebar = named(screen, u"sidebar"_s);
  return sidebar != nullptr && QMetaObject::invokeMethod(sidebar, request) &&
         QTest::qWaitFor(
             [&screen, &page] { return named(screen, page) != nullptr; }) &&
         pagesSettle(screen);
}

bool waitOpened(const QObject *popup) {
  return popup != nullptr && QTest::qWaitFor([popup] {
           return popup->property("opened").toBool();
         });
}

bool openDialog(Screen screen, const QString &name) {
  auto *dialog = named<QObject>(screen, name);
  return dialog != nullptr && QMetaObject::invokeMethod(dialog, "open") &&
         waitOpened(dialog);
}

bool openSidebar(Screen screen) {
  auto *shell = named<QObject>(screen, u"shell"_s);
  return shell != nullptr && shell->setProperty("sidebarOpen", true) &&
         waitOpened(named<QObject>(screen, u"sidebarDrawer"_s));
}

// Shows tab `tab` of the right panel of the open document.
bool showRightPanelTab(Screen screen, int tab) {
  if (screen.window->width() < 1200) {
    auto *shell = named<QObject>(screen, u"shell"_s);
    if (shell == nullptr || !shell->setProperty("rightPanelOpen", true) ||
        !waitOpened(named<QObject>(screen, u"rightDrawer"_s))) {
      return false;
    }
  }
  auto *tabs = named(screen, u"rightPanelTabs"_s);
  return tabs != nullptr && tabs->setProperty("currentIndex", tab);
}

// Shows tab `tab` of the right panel of the note at `path`.
bool openRightPanelOf(Screen screen, const QString &path, int tab) {
  return openNote(screen, path) && showRightPanelTab(screen, tab);
}

bool openRightPanel(Screen screen, int tab) {
  return openRightPanelOf(screen, u"Viewer/dialect.md"_s, tab);
}

bool openEditor(Screen screen) {
  auto *pane = named(screen, u"noteView"_s);
  auto *text = named(screen, u"editorText"_s);
  return openDialect(screen) && pane != nullptr && text != nullptr &&
         QMetaObject::invokeMethod(pane, "setEditing", Q_ARG(bool, true)) &&
         QTest::qWaitFor([text] { return text->hasActiveFocus(); });
}

bool openPicker(Screen screen) {
  if (!openEditor(screen)) {
    return false;
  }
  for (const char key : {'[', '[', 'N', 'o'}) {
    QTest::keyClick(screen.window, key);
  }
  return waitOpened(named<QObject>(screen, u"picker"_s));
}

bool openEditorFind(Screen screen) {
  auto *pane = named(screen, u"noteView"_s);
  return openEditor(screen) && QMetaObject::invokeMethod(pane, "openFind");
}

bool openFocusMode(Screen screen) {
  auto *editor = named(screen, u"noteEditor"_s);
  return openEditor(screen) && editor->setProperty("focusMode", true);
}

// The editor saves over a change of another app, and keeps its text in a
// conflict copy.
bool makeConflict(Screen screen, const Fixture &fixture) {
  screen.app->configuration().setAutoSavePause(50);
  if (!openEditor(screen)) {
    return false;
  }
  if (!fixture.data().put(fixture.repository(), u"Viewer/dialect.md"_s,
                          "# Theirs\n", thursdayMorning().addDays(1))) {
    return false;
  }
  screen.app->workspace().refresh();
  QTest::keyClick(screen.window, 'x');
  auto *banner = named(screen, u"conflictBanner"_s);
  return banner != nullptr &&
         QTest::qWaitFor([banner] { return banner->isVisible(); });
}

bool openSearch(Screen screen) {
  if (!typeSearch(screen.window, "note"_L1)) {
    return false;
  }
  QTest::keyClick(screen.window, Qt::Key_Return);
  auto *results = named(screen, u"searchResults"_s);
  return results != nullptr && QTest::qWaitFor([results] {
           return results->property("count").toInt() > 0;
         });
}

bool openRepositoryForm(Screen screen) {
  if (!openPage(screen, "repositoriesRequested", u"repositoriesPage"_s)) {
    return false;
  }
  auto *page = named(screen, u"repositoriesPage"_s);
  return QMetaObject::invokeMethod(
             page, "formRequested",
             Q_ARG(QString, screen.app->workspace().repositoryId())) &&
         QTest::qWaitFor([&screen] {
           return named(screen, u"repositoryForm"_s) != nullptr;
         }) &&
         pagesSettle(screen);
}

bool openBin(Screen screen) {
  auto *list = named(screen, u"noteList"_s);
  auto *notes = list == nullptr
                    ? nullptr
                    : list->property("model").value<NoteListModel *>();
  if (notes == nullptr || !QTest::qWaitFor([list] {
        return list->property("count").toInt() > 0;
      })) {
    return false;
  }
  // A reset of the list while it makes the rows of its buffer prints
  // "DelegateModel::cancel: index out range" (Qt 6.12).
  if (!QTest::qWaitFor([list] {
        QQuickItem *last = nullptr;
        QMetaObject::invokeMethod(
            list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, last),
            Q_ARG(int, list->property("count").toInt() - 1));
        return last != nullptr;
      })) {
    return false;
  }
  notes->moveToBin({u"Note 4.md"_s, u"Reading"_s});
  if (!openPage(screen, "binRequested", u"recycleBinPage"_s)) {
    return false;
  }
  auto *items = named(screen, u"binItems"_s);
  return items != nullptr && QTest::qWaitFor([items] {
           return items->property("count").toInt() == 2;
         });
}

// Opens the page `page` of the sidebar, then emits its signal `request` and
// waits for the page named `child`.
bool openChildPage(Screen screen, const char *request, const QString &child) {
  const auto [sidebarRequest, page] =
      child == u"syncLogPage"_s
          ? std::pair("syncRequested", u"syncPage"_s)
          : std::pair("settingsRequested", u"configurationPage"_s);
  if (!openPage(screen, sidebarRequest, page)) {
    return false;
  }
  return QMetaObject::invokeMethod(named(screen, page), request) &&
         QTest::qWaitFor(
             [&screen, &child] { return named(screen, child) != nullptr; }) &&
         pagesSettle(screen);
}

bool askHostKey(Screen screen) {
  const QList<QByteArray> line =
      QByteArray(testkeys::ed25519OpenSsh.publicLine.latin1()).split(' ');
  const HostKey key{.host = u"[git.example.com]:2222"_s,
                    .type = QString::fromLatin1(line.at(0)),
                    .key = QByteArray::fromBase64(line.at(1))};
  std::ignore = screen.app->service().askHostKey(key);
  return waitOpened(named<QObject>(screen, u"hostKeyDialog"_s));
}

#ifdef QTZETTEL_FORMAT_IMAGE
// Opens the image at `path`, and waits for its pixels or its problem.
bool openImage(Screen screen, const QString &path = u"photo.png"_s) {
  Workspace &workspace = screen.app->workspace();
  if (!QTest::qWaitFor(
          [&workspace] { return !workspace.repositoryId().isEmpty(); })) {
    return false;
  }
  workspace.setDocumentPath(path);
  return QTest::qWaitFor([&screen] {
    const auto *image = named(screen, u"imageItem"_s);
    const auto *problem = named(screen, u"imageProblem"_s);
    // Image.Ready
    return (image != nullptr && image->isVisible() &&
            image->property("status").toInt() == 1) ||
           (problem != nullptr && problem->isVisible());
  });
}
#endif

#ifdef QTZETTEL_FORMAT_CSV
// A visible item `name`, also a delegate, which has no QObject parent.
bool shows(Screen screen, const QString &name) {
  return std::ranges::any_of(
      visibleTree(screen.window->contentItem()),
      [&name](const QQuickItem *item) { return item->objectName() == name; });
}

// The table `path` in its grid, or in the panel of a file over the limit.
bool openTable(Screen screen, const QString &path) {
  Workspace &workspace = screen.app->workspace();
  if (!QTest::qWaitFor(
          [&workspace] { return !workspace.repositoryId().isEmpty(); })) {
    return false;
  }
  workspace.setDocumentPath(path);
  return QTest::qWaitFor([&screen, &path] {
    const auto *session = screen.window->findChild<CsvSession *>();
    return session != nullptr && session->path() == path &&
           (shows(screen, u"csvCell"_s) || shows(screen, u"csvTooLarge"_s));
  });
}

// large.csv, one byte over the limit of a table. The file is sparse: the
// session reads only its size.
bool writeLargeTable(const Fixture &fixture) {
  QFile large(fixture.data().filePath(fixture.repository(), u"large.csv"_s));
  return large.open(QIODevice::WriteOnly) &&
         large.resize((qint64{50} * 1024 * 1024) + 1);
}

bool openTableDialog(Screen screen, const QString &name) {
  return openTable(screen, u"data.csv"_s) && openDialog(screen, name);
}
#endif

#ifdef QTZETTEL_FORMAT_PDF
// Opens the PDF file at `path`, and waits until `shown` gives true.
template <typename Shown>
bool openPdf(Screen screen, const QString &path, Shown shown) {
  Workspace &workspace = screen.app->workspace();
  if (!QTest::qWaitFor(
          [&workspace] { return !workspace.repositoryId().isEmpty(); })) {
    return false;
  }
  workspace.setDocumentPath(path);
  // In the gate, under the load of the other tests, the first page of
  // letters.pdf took more than the 5 s of qWaitFor.
  return QTest::qWaitFor(shown, 30'000);
}

// The image of page `index` of the column. A page of the column is not a
// child of the window.
const QQuickItem *pageImage(Screen screen, int index) {
  auto *list = named(screen, u"pdfPageList"_s);
  QQuickItem *page = nullptr;
  if (list == nullptr ||
      !QMetaObject::invokeMethod(list, "itemAtIndex",
                                 Q_RETURN_ARG(QQuickItem *, page),
                                 Q_ARG(int, index)) ||
      page == nullptr) {
    return nullptr;
  }
  return page->findChild<QQuickItem *>(u"pdfPageImage"_s);
}

// Page `index` of the column shows its pixels.
bool pageShows(Screen screen, int index) {
  const QQuickItem *image = pageImage(screen, index);
  // Image.Ready
  return image != nullptr && image->property("status").toInt() == 1;
}

// Opens outline.pdf, and waits until its first page shows.
bool openOutlinePdf(Screen screen) {
  return openPdf(screen, u"Projects/outline.pdf"_s,
                 [screen] { return pageShows(screen, 0); });
}

// The list `name` shows, with rows.
bool listShows(Screen screen, const QString &name) {
  return QTest::qWaitFor([screen, &name] {
    const auto *list = named(screen, name);
    return list != nullptr && list->isVisible() &&
           list->property("count").toInt() > 0;
  });
}

// Finds a word of outline.pdf, and waits for its matches.
bool findInPdf(Screen screen) {
  if (!openOutlinePdf(screen)) {
    return false;
  }
  auto *view = named(screen, u"pdfView"_s);
  auto *field = named(screen, u"pdfFindField"_s);
  const auto *finder = named<QObject>(screen, u"pdfFinder"_s);
  return view != nullptr && field != nullptr && finder != nullptr &&
         QMetaObject::invokeMethod(view, "openFind") &&
         field->setProperty("text", u"Bottom"_s) && QTest::qWaitFor([finder] {
           return finder->property("count").toInt() > 0;
         });
}

// Asks whether to open a web link of outline.pdf.
bool askPdfLink(Screen screen) {
  if (!openOutlinePdf(screen)) {
    return false;
  }
  auto *dialog = named<QObject>(screen, u"pdfLinkDialog"_s);
  return dialog != nullptr &&
         QMetaObject::invokeMethod(
             dialog, "ask",
             Q_ARG(QUrl,
                   QUrl(u"https://example.com/reports/2026/"
                        u"the-report-of-the-year-with-a-long-name.html"_s))) &&
         waitOpened(dialog);
}
#endif

#ifdef QTZETTEL_FORMAT_PDF
// A task that holds the PDF engine until cleanup(): a load waits behind it.
struct EngineHold {
  std::binary_semaphore released{0};
  bool held = false;
};

EngineHold &engineHold() {
  static EngineHold hold;
  return hold;
}

void holdEngine() {
  PdfEngine *engine = PdfEngine::instance();
  if (engine == nullptr) {
    return;
  }
  engineHold().held = true;
  engine->post(
      {.file = 0,
       .lane = PdfEngine::Lane::Visible,
       .page = -1,
       .run = [](PdfEngine::Document *) { engineHold().released.acquire(); },
       .drop = {},
       .cancelled = {}});
}

void releaseEngine() {
  if (std::exchange(engineHold().held, false)) {
    engineHold().released.release();
  }
}

// Opens letters.pdf, 10,000 times the letter "a", and finds the letter.
bool findInLetters(Screen screen, const Fixture &fixture) {
  if (!fixture.data().put(fixture.repository(), u"Projects/letters.pdf"_s,
                          resourceBytes(u":/data/pdf/letters.pdf"_s)) ||
      !openPdf(screen, u"Projects/letters.pdf"_s,
               [screen] { return pageShows(screen, 0); })) {
    return false;
  }
  auto *view = named(screen, u"pdfView"_s);
  auto *field = named(screen, u"pdfFindField"_s);
  const auto *finder = named<QObject>(screen, u"pdfFinder"_s);
  return view != nullptr && field != nullptr && finder != nullptr &&
         QMetaObject::invokeMethod(view, "openFind") &&
         field->setProperty("text", u"a"_s) &&
         // In the gate, under the load of the other tests, this find took
         // more than the 5 s of qWaitFor.
         QTest::qWaitFor(
             [finder] {
               return finder->property("count").toInt() > 0 &&
                      !finder->property("running").toBool();
             },
             30'000);
}

// The state of the open PDF file, as PdfFile::State.
int pdfState(Screen screen) {
  const auto *view = named(screen, u"pdfView"_s);
  const auto *file =
      view == nullptr ? nullptr : view->property("pdfFile").value<QObject *>();
  return file == nullptr ? -1 : file->property("state").toInt();
}
#endif

// The model of the list of notes, once the list has rows.
NoteListModel *listModel(Screen screen) {
  auto *list = named(screen, u"noteList"_s);
  if (list == nullptr || !QTest::qWaitFor([list] {
        return list->property("count").toInt() > 0;
      })) {
    return nullptr;
  }
  return list->property("model").value<NoteListModel *>();
}

// Writes `files` into the repository, shows the folder `folder`, and scrolls
// the list to the row of the last file.
bool showNewFiles(Screen screen, const Fixture &fixture, const QString &folder,
                  const QList<std::pair<QString, QByteArray>> &files) {
  for (const auto &[path, bytes] : files) {
    if (!fixture.data().put(fixture.repository(), path, bytes)) {
      return false;
    }
  }
  NoteListModel *notes = listModel(screen);
  if (notes == nullptr) {
    return false;
  }
  Workspace &workspace = screen.app->workspace();
  workspace.setFolder(folder);
  workspace.refresh();
  if (!QTest::qWaitFor([notes, &files] {
        return std::ranges::all_of(files, [notes](const auto &file) {
          return notes->rowOf(file.first) >= 0;
        });
      })) {
    return false;
  }
  // ListView.Contain
  return QMetaObject::invokeMethod(
      named(screen, u"noteList"_s), "positionViewAtIndex",
      Q_ARG(int, notes->rowOf(files.constLast().first)), Q_ARG(int, 4));
}

QByteArray pngOf(QSize size, const QColor &color) {
  QImage image(size, QImage::Format_RGB32);
  image.fill(color);
  QByteArray bytes;
  QBuffer buffer(&bytes);
  return buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "png")
             ? bytes
             : QByteArray();
}

constexpr QByteArrayView shapeSvg =
    "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"600\" height=\"400\">"
    "<rect width=\"600\" height=\"400\" fill=\"#3A7BD5\"/>"
    "<circle cx=\"300\" cy=\"200\" r=\"150\" fill=\"#F2C14E\"/></svg>\n";

// A GIF of 2 × 2 pixels with two frames, red and blue, in a loop.
constexpr QByteArrayView dotsGif(
    "GIF89a\x02\x00\x02\x00\x80\x00\x00\xff\x00\x00\x00\x00\xff"
    "\x21\xff\x0bNETSCAPE2.0\x03\x01\x00\x00\x00"
    "\x21\xf9\x04\x00\x0a\x00\x00\x00\x2c\x00\x00\x00\x00\x02\x00\x02\x00\x00"
    "\x02\x04\x04\x41\x10\x05\x00"
    "\x21\xf9\x04\x00\x0a\x00\x00\x00\x2c\x00\x00\x00\x00\x02\x00\x02\x00\x00"
    "\x02\x04\x0c\xc3\x30\x05\x00\x3b",
    89);

// The list under a drag of a file of the user over its first folder row.
bool dragOverFolder(Screen screen, const Fixture &fixture) {
  NoteListModel *notes = listModel(screen);
  auto *list = named(screen, u"noteList"_s);
  const auto *dropArea = named(screen, u"importDropArea"_s);
  QQuickItem *row = nullptr;
  if (notes == nullptr || dropArea == nullptr || !notes->isFolderAt(0) ||
      !QMetaObject::invokeMethod(list, "itemAtIndex",
                                 Q_RETURN_ARG(QQuickItem *, row),
                                 Q_ARG(int, 0)) ||
      row == nullptr || !writeFile(fixture.outside(u"scan.pdf"_s), "%PDF")) {
    return false;
  }
  // The drag keeps the data until the window goes.
  auto *mime = new QMimeData;
  mime->setParent(screen.window);
  mime->setUrls({QUrl::fromLocalFile(fixture.outside(u"scan.pdf"_s))});
  const QPointF center = sceneRect(row).center();
  QDragEnterEvent enter(center, Qt::CopyAction, mime, Qt::LeftButton,
                        Qt::NoModifier);
  QCoreApplication::sendEvent(screen.window, &enter);
  QDragMoveEvent move(center, Qt::CopyAction, mime, Qt::LeftButton,
                      Qt::NoModifier);
  QCoreApplication::sendEvent(screen.window, &move);
  return dropArea->property("folderRow").toInt() == 0;
}

// Imports the file or folder `name` of the user, and waits for the end of
// the import.
bool importOutside(Screen screen, const Fixture &fixture, const QString &name) {
  auto *importer = screen.window->findChild<ImportController *>();
  if (importer == nullptr || listModel(screen) == nullptr) {
    return false;
  }
  importer->importUrls({QUrl::fromLocalFile(fixture.outside(name))}, {});
  return QTest::qWaitFor([importer] { return !importer->running(); });
}

// Activates a link of the open note to the table `target`, which is not
// there.
bool followMissingLink(Screen screen, const QString &target) {
  if (!openDialect(screen)) {
    return false;
  }
  auto *router = named(screen, u"markdownView"_s)->findChild<LinkRouter *>();
  if (router == nullptr) {
    return false;
  }
  router->activate(viewerHref(ViewerLink::Kind::Link, target));
  return waitOpened(named<QObject>(screen, u"toast"_s));
}

// Syncs with the remote of Remote::Declining, and waits for its refusal.
bool refusePush(Screen screen, const Fixture &fixture) {
  if (!fixture.key()) {
    return false;
  }
  QFuture<std::expected<void, QString>> stored =
      KeyManager::storeSecrets(screen.app->secrets(), *fixture.key());
  SyncController &sync = screen.app->sync();
  const auto busy = [&sync] {
    return sync.state() == SyncController::State::Queued ||
           sync.state() == SyncController::State::Running;
  };
  if (!QTest::qWaitFor([&stored] { return stored.isFinished(); }) ||
      !stored.result() || !QTest::qWaitFor([&busy] { return !busy(); })) {
    return false;
  }
  sync.syncNow();
  return QTest::qWaitFor(
      [&sync, &busy] {
        return !busy() && sync.status().contains(u"declined"_s);
      },
      30'000);
}

bool openNoteDialog(Screen screen, const QString &name) {
  return openDialect(screen) && openDialog(screen, name);
}

// A screen of the app, and how a test reaches it.
struct ScreenSpec {
  const char *name = nullptr;
  // The object name of the dialog that the screen shows, or null.
  const char *dialog = nullptr;
  Remote remote = Remote::None;
  bool (*show)(Screen, const Fixture &) = nullptr;
};

constexpr std::array screens{
    ScreenSpec{.name = "list",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen, const Fixture &) { return true; }},
    ScreenSpec{.name = "list-compact",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     screen.app->configuration().setListLayout(
                         AppConfiguration::ListLayout::Compact);
                     return true;
                   }},
    ScreenSpec{.name = "selection",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     auto *list = named(screen, u"noteList"_s);
                     auto *notes =
                         list->property("model").value<NoteListModel *>();
                     if (!QTest::qWaitFor([list] {
                           return list->property("count").toInt() > 3;
                         })) {
                       return false;
                     }
                     notes->toggleSelected(1);
                     notes->toggleSelected(3);
                     return true;
                   }},
    ScreenSpec{
        .name = "list-formats",
        .dialog = nullptr,
        .remote = Remote::None,
        .show =
            [](Screen screen, const Fixture &fixture) {
              // A build without a format does not list its files.
              QList<std::pair<QString, QByteArray>> files{
                  {u"Projects/Agenda.md"_s, "# Agenda\n"}};
#ifdef QTZETTEL_FORMAT_CSV
              files.append(
                  {u"Projects/Budget.csv"_s, "month,amount\nMay,12\n"});
#endif
#ifdef QTZETTEL_FORMAT_IMAGE
              files.append({u"Projects/photo.png"_s, pngOf({64, 48}, Qt::red)});
              files.append({u"Projects/shape.svg"_s, shapeSvg.toByteArray()});
              files.append({u"Projects/dots.gif"_s, dotsGif.toByteArray()});
#endif
              return showNewFiles(screen, fixture, u"Projects"_s, files);
            }},
    ScreenSpec{.name = "list-long-name",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     // A build without a format does not list its files.
                     QList<std::pair<QString, QByteArray>> files{
                         {u"Notes of the meeting about the budget of the "
                          u"northern region for each month of the next "
                          u"year.md"_s,
                          "# Notes\n"}};
#ifdef QTZETTEL_FORMAT_CSV
                     files.append({u"Quarterly figures of the northern region "
                                   u"with each month of the year and the "
                                   u"notes of the review.csv"_s,
                                   "a,b\n"});
#endif
#ifdef QTZETTEL_FORMAT_PDF
                     files.append(
                         {u"Minutes_of_the_meeting_of_the_board_of_"
                          u"directors_2026-03-05_final_version_3.pdf"_s,
                          "%PDF"});
#endif
                     return showNewFiles(screen, fixture, {}, files);
                   }},
    ScreenSpec{.name = "row-menu",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     NoteListModel *notes = listModel(screen);
                     auto *pane = named(screen, u"notesList"_s);
                     return notes != nullptr &&
                            QMetaObject::invokeMethod(
                                pane, "openRowMenu",
                                Q_ARG(int, notes->rowOf(u"data.csv"_s)),
                                Q_ARG(bool, false), Q_ARG(bool, false),
                                Q_ARG(bool, false)) &&
                            waitOpened(named<QObject>(screen, u"rowMenu"_s));
                   }},
    ScreenSpec{.name = "list-drop",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return dragOverFolder(screen, fixture);
                   }},
    ScreenSpec{.name = "sidebar",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return screen.window->width() >= 900 ||
                            openSidebar(screen);
                   }},
    ScreenSpec{.name = "sidebar-reading",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     readsHeld().store(true);
                     for (int number = 1; number <= 12; ++number) {
                       if (!fixture.data().put(
                               fixture.repository(),
                               u"Scans/scan %1.held"_s.arg(number), "scan")) {
                         return false;
                       }
                     }
                     Workspace &workspace = screen.app->workspace();
                     workspace.refresh();
                     // The files of the fixture can still wait for a
                     // thread behind the held reads.
                     return QTest::qWaitFor([&workspace] {
                              return workspace.pendingFiles() >= 12;
                            }) &&
                            (screen.window->width() >= 900 ||
                             openSidebar(screen)) &&
                            shows(screen, u"readingLine"_s);
                   }},
    ScreenSpec{.name = "viewer",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return openDialect(screen); }},
    ScreenSpec{
        .name = "outline",
        .dialog = nullptr,
        .remote = Remote::None,
        .show = [](Screen screen,
                   const Fixture &) { return openRightPanel(screen, 0); }},
    ScreenSpec{
        .name = "backlinks",
        .dialog = nullptr,
        .remote = Remote::None,
        .show = [](Screen screen,
                   const Fixture &) { return openRightPanel(screen, 1); }},
    ScreenSpec{
        .name = "tags",
        .dialog = nullptr,
        .remote = Remote::None,
        .show = [](Screen screen,
                   const Fixture &) { return openRightPanel(screen, 2); }},
    ScreenSpec{.name = "editor",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return openEditor(screen); }},
    ScreenSpec{.name = "picker",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return openPicker(screen); }},
    ScreenSpec{.name = "editor-find",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return openEditorFind(screen); }},
    ScreenSpec{.name = "focus-mode",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return openFocusMode(screen); }},
    ScreenSpec{.name = "conflict-copy",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = makeConflict},
    ScreenSpec{.name = "search",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return openSearch(screen); }},
    ScreenSpec{.name = "repositories",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPage(screen, "repositoriesRequested",
                                     u"repositoriesPage"_s);
                   }},
    ScreenSpec{
        .name = "repository-form",
        .dialog = nullptr,
        .remote = Remote::None,
        .show = [](Screen screen,
                   const Fixture &) { return openRepositoryForm(screen); }},
    ScreenSpec{.name = "configuration",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPage(screen, "settingsRequested",
                                     u"configurationPage"_s);
                   }},
    ScreenSpec{
        .name = "recycle-bin",
        .dialog = nullptr,
        .remote = Remote::None,
        .show = [](Screen screen, const Fixture &) { return openBin(screen); }},
    ScreenSpec{.name = "git-setup",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPage(screen, "syncRequested", u"syncPage"_s);
                   }},
    ScreenSpec{.name = "sync",
               .dialog = nullptr,
               .remote = Remote::Folder,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPage(screen, "syncRequested", u"syncPage"_s);
                   }},
    ScreenSpec{.name = "sync-log",
               .dialog = nullptr,
               .remote = Remote::Folder,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openChildPage(screen, "logRequested",
                                          u"syncLogPage"_s);
                   }},
    ScreenSpec{.name = "sync-refused",
               .dialog = nullptr,
               .remote = Remote::Declining,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return refusePush(screen, fixture) &&
                            openPage(screen, "syncRequested", u"syncPage"_s);
                   }},
    ScreenSpec{.name = "sync-log-refused",
               .dialog = nullptr,
               .remote = Remote::Declining,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return refusePush(screen, fixture) &&
                            openChildPage(screen, "logRequested",
                                          u"syncLogPage"_s);
                   }},
    ScreenSpec{.name = "key-manager",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openChildPage(screen, "keysRequested",
                                          u"keyManagerPage"_s);
                   }},
    ScreenSpec{.name = "github-account",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openChildPage(screen, "gitHubRequested",
                                          u"gitHubAccountPage"_s);
                   }},
    ScreenSpec{.name = "github-picker",
               .dialog = "gitHubPicker",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"gitHubPicker"_s);
                   }},
    ScreenSpec{.name = "new-note",
               .dialog = "newNoteDialog",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"newNoteDialog"_s);
                   }},
    ScreenSpec{.name = "new-menu",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"addMenu"_s);
                   }},
    ScreenSpec{.name = "import-question",
               .dialog = "importQuestion",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"importQuestion"_s);
                   }},
    ScreenSpec{.name = "import-result",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return writeFile(fixture.outside(u"receipt.zip"_s),
                                      "PK\x05\x06") &&
                            importOutside(screen, fixture, u"receipt.zip"_s) &&
                            waitOpened(named<QObject>(screen, u"notice"_s));
                   }},
    ScreenSpec{
        .name = "import-folder",
        .dialog = nullptr,
        .remote = Remote::None,
        .show =
            [](Screen screen, const Fixture &fixture) {
              return QDir().mkpath(fixture.outside(u"Holiday photos"_s)) &&
                     importOutside(screen, fixture, u"Holiday photos"_s) &&
                     waitOpened(named<QObject>(screen, u"toast"_s));
            }},
#if defined(QTZETTEL_FORMAT_CSV) || defined(QTZETTEL_FORMAT_PDF) ||            \
    defined(QTZETTEL_FORMAT_IMAGE)
    // A link to a missing file of a format of the build. Without one, the
    // link is to a note, and the dialog that creates it shows.
    ScreenSpec{.name = "missing-file-link",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
#ifdef QTZETTEL_FORMAT_CSV
                     return followMissingLink(screen, u"Archive/data.csv"_s);
#elifdef QTZETTEL_FORMAT_PDF
                     return followMissingLink(screen, u"Archive/report.pdf"_s);
#else
                     return followMissingLink(screen, u"Archive/photo.png"_s);
#endif
                   }},
#endif
#ifdef QTZETTEL_FORMAT_IMAGE
    ScreenSpec{.name = "image",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return openImage(screen); }},
    ScreenSpec{.name = "image-over-the-limit",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     QImageReader::setAllocationLimit(1);
                     QTest::ignoreMessage(
                         QtWarningMsg,
                         QRegularExpression(
                             u"exceeds the current allocation"_s));
                     QTest::ignoreMessage(
                         QtWarningMsg,
                         QRegularExpression(u"Error decoding.*photo\\.png"_s));
                     return openImage(screen) &&
                            named(screen, u"imageProblem"_s)->isVisible();
                   }},
    ScreenSpec{.name = "image-animated",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return fixture.data().put(fixture.repository(),
                                               u"dots.gif"_s, dotsGif) &&
                            openImage(screen, u"dots.gif"_s) &&
                            named(screen, u"imageItem"_s)
                                ->inherits("QQuickAnimatedImage");
                   }},
    ScreenSpec{.name = "image-vector",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return fixture.data().put(fixture.repository(),
                                               u"shape.svg"_s, shapeSvg) &&
                            openImage(screen, u"shape.svg"_s) &&
                            !named(screen, u"imageProblem"_s)->isVisible();
                   }},
    ScreenSpec{.name = "image-rotated",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openImage(screen) &&
                            QMetaObject::invokeMethod(
                                named(screen, u"imageView"_s), "rotate");
                   }},
    ScreenSpec{.name = "image-zoomed",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     if (!openImage(screen)) {
                       return false;
                     }
                     auto *view = named(screen, u"imageView"_s);
                     return QMetaObject::invokeMethod(
                         view, "zoomAt", Q_ARG(double, 4.0),
                         Q_ARG(QPointF,
                               QPointF(view->width() / 2, view->height() / 2)));
                   }},
    ScreenSpec{.name = "image-broken",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return fixture.data().put(fixture.repository(),
                                               u"broken.png"_s,
                                               "This is text.\n") &&
                            openImage(screen, u"broken.png"_s) &&
                            named(screen, u"imageProblem"_s)->isVisible();
                   }},
    ScreenSpec{.name = "image-info",
               .dialog = "noteInfoDialog",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openImage(screen) &&
                            openDialog(screen, u"noteInfoDialog"_s);
                   }},
#endif
#ifdef QTZETTEL_FORMAT_CSV
    ScreenSpec{.name = "table",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openTable(screen, u"data.csv"_s);
                   }},
    ScreenSpec{.name = "table-open-cell",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openTable(screen, u"data.csv"_s) &&
                            QMetaObject::invokeMethod(
                                named(screen, u"csvGrid"_s), "openRequested",
                                Q_ARG(int, 0), Q_ARG(int, 0),
                                Q_ARG(QVariant, QVariant())) &&
                            QTest::qWaitFor([&screen] {
                              return shows(screen, u"csvCellEditor"_s);
                            });
                   }},
    ScreenSpec{.name = "table-error",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     // The quote of the sixth record is not closed.
                     return fixture.data().put(
                                fixture.repository(), u"broken.csv"_s,
                                "a,b\n1,2\n3,4\n5,6\n7,8\n9,\"x\n") &&
                            openTable(screen, u"broken.csv"_s) &&
                            QTest::qWaitFor([&screen] {
                              return shows(screen, u"csvErrorBanner"_s);
                            });
                   }},
    ScreenSpec{.name = "table-format",
               .dialog = "csvFormatSheet",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openTableDialog(screen, u"csvFormatSheet"_s);
                   }},
    ScreenSpec{.name = "table-convert",
               .dialog = "csvConvertDialog",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openTableDialog(screen, u"csvConvertDialog"_s);
                   }},
    ScreenSpec{.name = "table-over-the-limit",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return writeLargeTable(fixture) &&
                            openTable(screen, u"large.csv"_s) &&
                            shows(screen, u"csvTooLarge"_s);
                   }},
    ScreenSpec{.name = "table-empty",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     Workspace &workspace = screen.app->workspace();
                     if (!fixture.data().put(fixture.repository(),
                                             u"empty.csv"_s, "") ||
                         !QTest::qWaitFor([&workspace] {
                           return !workspace.repositoryId().isEmpty();
                         })) {
                       return false;
                     }
                     workspace.setDocumentPath(u"empty.csv"_s);
                     return QTest::qWaitFor([&screen] {
                       const auto *session =
                           screen.window->findChild<CsvSession *>();
                       return session != nullptr &&
                              session->path() == u"empty.csv"_s &&
                              shows(screen, u"csvFormatBar"_s) &&
                              !shows(screen, u"csvErrorBanner"_s);
                     });
                   }},
    ScreenSpec{.name = "table-info",
               .dialog = "noteInfoDialog",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openTableDialog(screen, u"noteInfoDialog"_s);
                   }},
#endif
#ifdef QTZETTEL_FORMAT_PDF
    ScreenSpec{.name = "pdf",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return openOutlinePdf(screen); }},
    ScreenSpec{.name = "pdf-find",
               .dialog = nullptr,
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return findInPdf(screen); }},
    ScreenSpec{.name = "pdf-outline",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openOutlinePdf(screen) &&
                            showRightPanelTab(screen, 0) &&
                            listShows(screen, u"pdfOutlineList"_s);
                   }},
    ScreenSpec{.name = "pdf-pages",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openOutlinePdf(screen) &&
                            showRightPanelTab(screen, 1) &&
                            listShows(screen, u"pdfPagesList"_s);
                   }},
    ScreenSpec{.name = "pdf-password",
               .dialog = "pdfPasswordDialog",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPdf(screen, u"Projects/locked.pdf"_s, [screen] {
                       const auto *dialog =
                           named<QObject>(screen, u"pdfPasswordDialog"_s);
                       return dialog != nullptr &&
                              dialog->property("opened").toBool();
                     });
                   }},
    ScreenSpec{.name = "pdf-link",
               .dialog = "pdfLinkDialog",
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return askPdfLink(screen); }},
    ScreenSpec{.name = "pdf-broken",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPdf(screen, u"Projects/broken.pdf"_s, [screen] {
                       const auto *problem = named(screen, u"pdfProblem"_s);
                       return problem != nullptr && problem->isVisible();
                     });
                   }},
    ScreenSpec{
        .name = "pdf-rotated-page",
        .dialog = nullptr,
        .remote = Remote::None,
        .show =
            [](Screen screen, const Fixture &) {
              return openOutlinePdf(screen) &&
                     QMetaObject::invokeMethod(named(screen, u"pdfView"_s),
                                               "goToPage", Q_ARG(int, 1)) &&
                     QTest::qWaitFor([screen] { return pageShows(screen, 1); });
            }},
    ScreenSpec{.name = "pdf-dark",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     if (!openOutlinePdf(screen)) {
                       return false;
                     }
                     const QUrl light =
                         pageImage(screen, 0)->property("source").toUrl();
                     return named<QObject>(screen, u"pdfViewState"_s)
                                ->setProperty("dark", true) &&
                            QTest::qWaitFor([screen, &light] {
                              const QQuickItem *image = pageImage(screen, 0);
                              return image != nullptr &&
                                     image->property("source").toUrl() !=
                                         light &&
                                     pageShows(screen, 0);
                            });
                   }},
    ScreenSpec{.name = "pdf-many-matches",
               .dialog = nullptr,
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return findInLetters(screen, fixture);
                   }},
    ScreenSpec{
        .name = "pdf-loading",
        .dialog = nullptr,
        .remote = Remote::None,
        .show =
            [](Screen screen, const Fixture &) {
              holdEngine();
              return openPdf(screen, u"Projects/outline.pdf"_s, [screen] {
                const auto *view = named(screen, u"pdfView"_s);
                const auto *file =
                    view == nullptr
                        ? nullptr
                        : view->property("pdfFile").value<QObject *>();
                // PdfFile.Loading, after the read of the file.
                return file != nullptr &&
                       !file->property("url").toUrl().isEmpty() &&
                       pdfState(screen) == 0;
              });
            }},
    ScreenSpec{
        .name = "pdf-unsupported",
        .dialog = nullptr,
        .remote = Remote::None,
        .show =
            [](Screen screen, const Fixture &fixture) {
              return fixture.data().put(
                         fixture.repository(), u"Projects/unsupported.pdf"_s,
                         resourceBytes(u":/data/pdf/unsupported.pdf"_s)) &&
                     openPdf(screen, u"Projects/unsupported.pdf"_s, [screen] {
                       // PdfFile.Unsupported
                       return pdfState(screen) == 4;
                     });
            }},
    ScreenSpec{.name = "pdf-info",
               .dialog = "noteInfoDialog",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openOutlinePdf(screen) &&
                            openDialog(screen, u"noteInfoDialog"_s);
                   }},
#endif
    ScreenSpec{.name = "rename",
               .dialog = "noteRenameDialog",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openNoteDialog(screen, u"noteRenameDialog"_s);
                   }},
    ScreenSpec{.name = "delete",
               .dialog = "noteDeleteDialog",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openNoteDialog(screen, u"noteDeleteDialog"_s);
                   }},
    ScreenSpec{.name = "note-info",
               .dialog = "noteInfoDialog",
               .remote = Remote::None,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openNoteDialog(screen, u"noteInfoDialog"_s);
                   }},
    ScreenSpec{.name = "sync-stopped",
               .dialog = "syncStoppedDialog",
               .remote = Remote::Folder,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"syncStoppedDialog"_s);
                   }},
    ScreenSpec{.name = "host-key",
               .dialog = "hostKeyDialog",
               .remote = Remote::None,
               .show = [](Screen screen,
                          const Fixture &) { return askHostKey(screen); }},
};

// Gives `window` the size of its controls and its scheme.
bool applyLook(QQuickWindow *window, const Look &look) {
  QQmlContext *context = qmlContext(window);
  return (!look.touch || QQmlProperty(window, u"Theme.componentSize"_s, context)
                             .write(touchSize)) &&
         QQmlProperty(window, u"Theme.colorScheme"_s, context)
             .write(static_cast<int>(look.dark ? Qt::ColorScheme::Dark
                                               : Qt::ColorScheme::Light));
}

// Loads the main window of `app` in `look`, and shows the screen `spec` there.
QQuickWindow *showScreen(App &app, const Fixture &fixture,
                         const ScreenSpec &spec, const Look &look) {
  QQuickWindow *window = app.load(look.size);
  if (window == nullptr || !QTest::qWaitForWindowExposed(window) ||
      !applyLook(window, look)) {
    return nullptr;
  }
  const Screen screen{.app = &app, .window = window};
  auto *list = named(screen, u"noteList"_s);
  if (list == nullptr || !QTest::qWaitFor([list] {
        return list->property("count").toInt() > 0;
      })) {
    return nullptr;
  }
  if (!spec.show(screen, fixture) || !pagesSettle(screen) ||
      !QQuickTest::qWaitForPolish(window)) {
    return nullptr;
  }
  return window;
}

// Object names of items that scroll sideways on purpose.
bool scrollsSideways(const QQuickItem *item) {
  static const QStringList names{u"codeFlickable"_s, u"tableFlickable"_s,
                                 u"editorToolbar"_s, u"breadcrumb"_s,
                                 u"searchChips"_s,   u"imageFlickable"_s};
  return names.contains(item->objectName());
}

// The visible items below the content of `window` that reach past its left or
// right edge, without the content of an item that scrolls sideways. A page that
// scrolls up and down clips its content, so the walk goes into clipped items.
QStringList itemsWiderThan(QQuickWindow *window) {
  QList<QQuickItem *> items{window->contentItem()};
  for (qsizetype next = 0; next < items.size(); ++next) {
    if (scrollsSideways(items.at(next))) {
      continue;
    }
    const QList<QQuickItem *> children = items.at(next)->childItems();
    for (QQuickItem *child : children) {
      if (child->isVisible()) {
        items.append(child);
      }
    }
  }
  QStringList wide;
  wide.reserve(items.size());
  for (const QQuickItem *item : std::as_const(items)) {
    const QRectF rect = sceneRect(item);
    if (rect.width() > 0 &&
        (rect.left() < -0.5 || rect.right() > window->width() + 0.5)) {
      wide.append(u"%1 %2 from %3 to %4"_s.arg(
          QString::fromLatin1(item->metaObject()->className()),
          item->objectName(), QString::number(rect.left()),
          QString::number(rect.right())));
    }
  }
  return wide;
}

// The open popups of the dialog `dialog`, as their backgrounds.
QList<QQuickItem *> openPopupsOf(const QObject *dialog) {
  const QList<QObject *> children =
      dialog->findChildren<QObject *>(Qt::FindDirectChildrenOnly);
  QList<QQuickItem *> backgrounds;
  backgrounds.reserve(children.size());
  for (const QObject *child : children) {
    auto *background = child->property("background").value<QQuickItem *>();
    if (qobject_cast<const QQuickItem *>(child) == nullptr &&
        child->property("opened").toBool() && background != nullptr) {
      backgrounds.append(background);
    }
  }
  return backgrounds;
}

void addScreenRows(bool dialogsOnly) {
  QTest::addColumn<int>("screen");
  for (size_t index = 0; index < screens.size(); ++index) {
    if (!dialogsOnly || screens.at(index).dialog != nullptr) {
      QTest::newRow(screens.at(index).name) << static_cast<int>(index);
    }
  }
}

} // namespace

class tst_Screens : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void cleanup() const;
  void eachScreenLoadsWithNoWarning_data();
  void eachScreenLoadsWithNoWarning();
  void noItemIsWiderThanTheWindowAt360_data();
  void noItemIsWiderThanTheWindowAt360();
  void dialogsAreSheetsUnder600_data();
  void dialogsAreSheetsUnder600();
  void taskBoxStaysBetweenTheColumnAndItsText();
  void syncStatusStaysBesideTheSyncButton();
  void documentBarFitsAtEachLook_data();
  void documentBarFitsAtEachLook();
  void saveShots_data();
  void saveShots();

private:
  GitLibrary m_gitLibrary;
  int m_imageLimit = QImageReader::allocationLimit();
  QTemporaryDir m_emptyGitConfiguration;
};

void tst_Screens::initTestCase() {
  QQuickStyle::setStyle(u"QtUiLib"_s);
  QVERIFY(m_emptyGitConfiguration.isValid());
  QVERIFY(isolateGitConfiguration(m_emptyGitConfiguration.path()));
}

void tst_Screens::init() { failOnUnexpectedWarnings(); }

void tst_Screens::cleanup() const {
  QImageReader::setAllocationLimit(m_imageLimit);
  readsHeld().store(false);
#ifdef QTZETTEL_FORMAT_PDF
  releaseEngine();
#endif
}

// Each screen in both schemes, at the width of a phone.
void tst_Screens::eachScreenLoadsWithNoWarning_data() {
  QTest::addColumn<int>("screen");
  QTest::addColumn<int>("look");
  for (size_t index = 0; index < screens.size(); ++index) {
    for (const int look : {0, 1}) {
      const QByteArray row = QByteArray(screens.at(index).name) + '-' +
                             QByteArray(lookAt(look).name);
      QTest::newRow(row.constData()) << static_cast<int>(index) << look;
    }
  }
}

void tst_Screens::eachScreenLoadsWithNoWarning() {
  QFETCH(int, screen);
  QFETCH(int, look);
  const ScreenSpec &spec = screens.at(static_cast<size_t>(screen));
  if (lacksSshd(spec.remote)) {
    QSKIP("No sshd");
  }
  const Fixture fixture(spec.remote);
  QVERIFY(fixture.isValid());
  App app(fixture.data(), noGitHub(), addHeldFormat);
  QVERIFY(showScreen(app, fixture, spec, lookAt(look)));
}

void tst_Screens::noItemIsWiderThanTheWindowAt360_data() {
  addScreenRows(false);
}

void tst_Screens::noItemIsWiderThanTheWindowAt360() {
  QFETCH(int, screen);
  const ScreenSpec &spec = screens.at(static_cast<size_t>(screen));
  if (lacksSshd(spec.remote)) {
    QSKIP("No sshd");
  }
  const Fixture fixture(spec.remote);
  QVERIFY(fixture.isValid());
  App app(fixture.data(), noGitHub(), addHeldFormat);
  QQuickWindow *window = showScreen(app, fixture, spec, looks.front());
  QVERIFY(window);
  QCOMPARE(window->size(), phone);

  const QStringList wide = itemsWiderThan(window);

  QVERIFY2(wide.isEmpty(), qPrintable(wide.join(u"; "_s)));
}

void tst_Screens::dialogsAreSheetsUnder600_data() { addScreenRows(true); }

void tst_Screens::dialogsAreSheetsUnder600() {
  QFETCH(int, screen);
  const ScreenSpec &spec = screens.at(static_cast<size_t>(screen));
  if (lacksSshd(spec.remote)) {
    QSKIP("No sshd");
  }
  const Fixture fixture(spec.remote);
  QVERIFY(fixture.isValid());
  App app(fixture.data(), noGitHub(), addHeldFormat);
  QQuickWindow *window = showScreen(app, fixture, spec, looks.front());
  QVERIFY(window);
  const auto *dialog =
      window->findChild<QObject *>(QString::fromLatin1(spec.dialog));
  QVERIFY(dialog);

  const QList<QQuickItem *> popups = openPopupsOf(dialog);

  QCOMPARE(popups.size(), 1);
  const QRectF rect = sceneRect(popups.constFirst());
  QCOMPARE(rect.left(), 0.0);
  QCOMPARE(rect.right(), static_cast<qreal>(window->width()));
}

void tst_Screens::documentBarFitsAtEachLook_data() {
  QTest::addColumn<int>("screen");
  QTest::addColumn<int>("look");
  for (size_t index = 0; index < screens.size(); ++index) {
    const QByteArray name(screens.at(index).name);
    if (name != "viewer" && name != "image" && name != "image-zoomed" &&
        name != "image-broken" && name != "table" && name != "table-empty" &&
        name != "pdf" && name != "pdf-find" && name != "pdf-many-matches" &&
        name != "pdf-link" && name != "pdf-loading") {
      continue;
    }
    for (size_t look = 0; look < looks.size() + wideTouchLooks.size(); ++look) {
      const QByteArray row =
          name + '-' + QByteArray(lookAt(static_cast<int>(look)).name);
      QTest::newRow(row.constData())
          << static_cast<int>(index) << static_cast<int>(look);
    }
  }
}

// Each control of the bar of a document is in the window, and from 600 px the
// title has room for a few words.
void tst_Screens::documentBarFitsAtEachLook() {
  QFETCH(int, screen);
  QFETCH(int, look);
  const ScreenSpec &spec = screens.at(static_cast<size_t>(screen));
  if (lacksSshd(spec.remote)) {
    QSKIP("No sshd");
  }
  const Fixture fixture(spec.remote);
  QVERIFY(fixture.isValid());
  App app(fixture.data(), noGitHub(), addHeldFormat);
  QQuickWindow *window = showScreen(app, fixture, spec, lookAt(look));
  QVERIFY(window);
  const auto *title = window->findChild<QQuickItem *>(u"documentTitle"_s);
  QVERIFY(title);
  QList<QQuickItem *> items{title->parentItem()};
  for (qsizetype next = 0; next < items.size(); ++next) {
    const QList<QQuickItem *> children = items.at(next)->childItems();
    for (QQuickItem *child : children) {
      if (child->isVisible() && child->width() > 0) {
        items.append(child);
      }
    }
  }

  QStringList outside;
  outside.reserve(items.size());
  for (const QQuickItem *item : std::as_const(items)) {
    const QRectF rect = sceneRect(item);
    if (rect.left() < -0.5 || rect.right() > window->width() + 0.5) {
      outside.append(u"%1 %2 from %3 to %4"_s.arg(
          QString::fromLatin1(item->metaObject()->className()),
          item->objectName(), QString::number(rect.left()),
          QString::number(rect.right())));
    }
  }
  QVERIFY2(outside.isEmpty(), qPrintable(outside.join(u"; "_s)));
  QVERIFY2(window->width() < 600 || title->width() >= 96,
           qPrintable(QString::number(title->width())));
}

// The box of a task sits between the left edge of the text column and its
// own text.
void tst_Screens::taskBoxStaysBetweenTheColumnAndItsText() {
  const auto *const viewer =
      std::ranges::find_if(screens, [](const ScreenSpec &spec) {
        return qstrcmp(spec.name, "viewer") == 0;
      });
  const Fixture fixture(Remote::None);
  QVERIFY(fixture.isValid());
  App app(fixture.data(), noGitHub(), addHeldFormat);
  QQuickWindow *window = showScreen(app, fixture, *viewer, looks.front());
  QVERIFY(window);
  QList<QQuickItem *> texts = visibleTree(window->contentItem());
  QList<QQuickItem *> boxes = texts;
  texts.removeIf([](const QQuickItem *item) {
    return item->objectName() != u"rowText"_s;
  });
  boxes.removeIf([](const QQuickItem *item) {
    return item->objectName() != u"taskBox"_s;
  });
  QVERIFY(!texts.isEmpty());
  QCOMPARE(boxes.size(), 2);

  const qreal column =
      sceneRect(*std::ranges::min_element(texts, {},
                                          [](const QQuickItem *text) {
                                            return sceneRect(text).left();
                                          }))
          .left();

  for (const QQuickItem *box : std::as_const(boxes)) {
    const auto *text = box->parentItem()->findChild<QQuickItem *>(u"rowText"_s);
    QVERIFY(text);
    QCOMPARE_GE(sceneRect(box).left(), column);
    QCOMPARE_LE(sceneRect(box).right(), sceneRect(text).left());
  }
}

// After a refused push, the status of the sidebar, with the text of the
// server, stays out of the button "Sync now".
void tst_Screens::syncStatusStaysBesideTheSyncButton() {
  const auto *const refused =
      std::ranges::find_if(screens, [](const ScreenSpec &spec) {
        return qstrcmp(spec.name, "sync-refused") == 0;
      });
  if (lacksSshd(Remote::Declining)) {
    QSKIP("No sshd");
  }
  const Fixture fixture(Remote::Declining);
  QVERIFY(fixture.isValid());
  App app(fixture.data(), noGitHub(), addHeldFormat);
  // 1280-light: the sidebar is a column.
  QQuickWindow *window = showScreen(app, fixture, *refused, looks.at(3));
  QVERIFY(window);
  const auto *status = window->findChild<QQuickItem *>(u"syncStatusLine"_s);
  const auto *button = window->findChild<QQuickItem *>(u"syncButton"_s);
  QVERIFY(status);
  QVERIFY(button);

  const QRectF text(sceneRect(status).topLeft(),
                    QSizeF(status->property("contentWidth").toReal(),
                           status->property("contentHeight").toReal()));

  QVERIFY2(!text.intersects(sceneRect(button)),
           qPrintable(u"text %1 %2 %3 %4"_s.arg(text.left())
                          .arg(text.top())
                          .arg(text.right())
                          .arg(text.bottom())));
}

void tst_Screens::saveShots_data() {
  QTest::addColumn<int>("look");
  QTest::addColumn<int>("screen");
  for (size_t look = 0; look < looks.size(); ++look) {
    for (size_t index = 0; index < screens.size(); ++index) {
      const QByteArray name =
          QByteArray(looks.at(look).name) + '-' + screens.at(index).name;
      QTest::newRow(name.constData())
          << static_cast<int>(look) << static_cast<int>(index);
    }
  }
}

// Not a test: with QTZETTEL_SHOTS set to a folder, saves each screen there as
// a PNG file, for the review by eye.
void tst_Screens::saveShots() {
  QFETCH(int, look);
  QFETCH(int, screen);
  const QString folder = qEnvironmentVariable("QTZETTEL_SHOTS");
  if (folder.isEmpty()) {
    QSKIP("QTZETTEL_SHOTS names no folder");
  }
  const ScreenSpec &spec = screens.at(static_cast<size_t>(screen));
  if (lacksSshd(spec.remote)) {
    QSKIP("No sshd");
  }
  const Fixture fixture(spec.remote);
  QVERIFY(fixture.isValid());
  App app(fixture.data(), noGitHub(), addHeldFormat);
  QQuickWindow *window =
      showScreen(app, fixture, spec, looks.at(static_cast<size_t>(look)));
  QVERIFY(window);
  // The fades of popups and toasts end.
  QTest::qWait(300);

  const QImage image = window->grabWindow();

  QVERIFY(!image.isNull());
  QVERIFY(image.save(QDir(folder).filePath(
      QString::fromLatin1(QTest::currentDataTag()) + u".png"_s)));
}

QTEST_MAIN(tst_Screens)
#include "tst_screens.moc"
