#include "appdata.h"
#include "apppaths.h"
#include "appwindow.h"
#ifdef QTZETTEL_FORMAT_CSV
#include "csvsession.h"
#endif
#include "gitlibrary.h"
#include "gittesting.h"
#include "knownhosts.h"
#include "noteformats.h"
#include "notelistmodel.h"
#include "repository.h"
#include "repositoryregistry.h"
#include "sshkeys.h"
#include "syncservice.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QByteArray>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFuture>
#include <QIODevice>
#include <QImage>
#include <QImageReader>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QVariant>
#include <QtQuickTest/quicktest.h>

#include <algorithm>
#include <array>
#include <expected>
#include <optional>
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

class Fixture {
public:
  // With `synced`, the repository syncs with a bare remote.
  explicit Fixture(bool synced) {
    auto repository = m_data.addRepository(u"Notes"_s);
    if (!repository || !writeNotes(*repository) ||
        !writeDialect(m_data, *repository) ||
        (synced && !setRemote(*repository))) {
      return;
    }
    m_repository = *std::move(repository);
  }

  [[nodiscard]] bool isValid() const { return m_repository.has_value(); }
  [[nodiscard]] const AppData &data() const { return m_data; }
  [[nodiscard]] const Repository &repository() const { return *m_repository; }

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

  AppData m_data;
  QTemporaryDir m_remote;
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
bool openImage(Screen screen) {
  Workspace &workspace = screen.app->workspace();
  if (!QTest::qWaitFor(
          [&workspace] { return !workspace.repositoryId().isEmpty(); })) {
    return false;
  }
  workspace.setDocumentPath(u"photo.png"_s);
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
  return QTest::qWaitFor(shown);
}

// Opens outline.pdf, and waits until its first page shows. A page of the
// column is not a child of the window.
bool openOutlinePdf(Screen screen) {
  return openPdf(screen, u"Projects/outline.pdf"_s, [screen] {
    auto *list = named(screen, u"pdfPageList"_s);
    QQuickItem *page = nullptr;
    if (list == nullptr ||
        !QMetaObject::invokeMethod(list, "itemAtIndex",
                                   Q_RETURN_ARG(QQuickItem *, page),
                                   Q_ARG(int, 0)) ||
        page == nullptr) {
      return false;
    }
    const auto *image = page->findChild<QQuickItem *>(u"pdfPageImage"_s);
    // Image.Ready
    return image != nullptr && image->property("status").toInt() == 1;
  });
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

bool openNoteDialog(Screen screen, const QString &name) {
  return openDialect(screen) && openDialog(screen, name);
}

// A screen of the app, and how a test reaches it.
struct ScreenSpec {
  const char *name = nullptr;
  // The object name of the dialog that the screen shows, or null.
  const char *dialog = nullptr;
  bool synced = false;
  bool (*show)(Screen, const Fixture &) = nullptr;
};

constexpr std::array screens{
    ScreenSpec{.name = "list",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen, const Fixture &) { return true; }},
    ScreenSpec{.name = "list-compact",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     screen.app->configuration().setListLayout(
                         AppConfiguration::ListLayout::Compact);
                     return true;
                   }},
    ScreenSpec{.name = "selection",
               .dialog = nullptr,
               .synced = false,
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
    ScreenSpec{.name = "sidebar",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return screen.window->width() >= 900 ||
                            openSidebar(screen);
                   }},
    ScreenSpec{.name = "viewer",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return openDialect(screen); }},
    ScreenSpec{
        .name = "outline",
        .dialog = nullptr,
        .synced = false,
        .show = [](Screen screen,
                   const Fixture &) { return openRightPanel(screen, 0); }},
    ScreenSpec{
        .name = "backlinks",
        .dialog = nullptr,
        .synced = false,
        .show = [](Screen screen,
                   const Fixture &) { return openRightPanel(screen, 1); }},
    ScreenSpec{
        .name = "tags",
        .dialog = nullptr,
        .synced = false,
        .show = [](Screen screen,
                   const Fixture &) { return openRightPanel(screen, 2); }},
    ScreenSpec{.name = "editor",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return openEditor(screen); }},
    ScreenSpec{.name = "picker",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return openPicker(screen); }},
    ScreenSpec{.name = "editor-find",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return openEditorFind(screen); }},
    ScreenSpec{.name = "focus-mode",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return openFocusMode(screen); }},
    ScreenSpec{.name = "conflict-copy",
               .dialog = nullptr,
               .synced = false,
               .show = makeConflict},
    ScreenSpec{.name = "search",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return openSearch(screen); }},
    ScreenSpec{.name = "repositories",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPage(screen, "repositoriesRequested",
                                     u"repositoriesPage"_s);
                   }},
    ScreenSpec{
        .name = "repository-form",
        .dialog = nullptr,
        .synced = false,
        .show = [](Screen screen,
                   const Fixture &) { return openRepositoryForm(screen); }},
    ScreenSpec{.name = "configuration",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPage(screen, "settingsRequested",
                                     u"configurationPage"_s);
                   }},
    ScreenSpec{
        .name = "recycle-bin",
        .dialog = nullptr,
        .synced = false,
        .show = [](Screen screen, const Fixture &) { return openBin(screen); }},
    ScreenSpec{.name = "git-setup",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPage(screen, "syncRequested", u"syncPage"_s);
                   }},
    ScreenSpec{.name = "sync",
               .dialog = nullptr,
               .synced = true,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPage(screen, "syncRequested", u"syncPage"_s);
                   }},
    ScreenSpec{.name = "sync-log",
               .dialog = nullptr,
               .synced = true,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openChildPage(screen, "logRequested",
                                          u"syncLogPage"_s);
                   }},
    ScreenSpec{.name = "key-manager",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openChildPage(screen, "keysRequested",
                                          u"keyManagerPage"_s);
                   }},
    ScreenSpec{.name = "github-account",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openChildPage(screen, "gitHubRequested",
                                          u"gitHubAccountPage"_s);
                   }},
    ScreenSpec{.name = "github-picker",
               .dialog = "gitHubPicker",
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"gitHubPicker"_s);
                   }},
    ScreenSpec{.name = "new-note",
               .dialog = "newNoteDialog",
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"newNoteDialog"_s);
                   }},
    ScreenSpec{.name = "new-menu",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"addMenu"_s);
                   }},
    ScreenSpec{.name = "import-question",
               .dialog = "importQuestion",
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"importQuestion"_s);
                   }},
#ifdef QTZETTEL_FORMAT_IMAGE
    ScreenSpec{.name = "image",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return openImage(screen); }},
    ScreenSpec{.name = "image-over-the-limit",
               .dialog = nullptr,
               .synced = false,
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
#endif
#ifdef QTZETTEL_FORMAT_CSV
    ScreenSpec{.name = "table",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openTable(screen, u"data.csv"_s);
                   }},
    ScreenSpec{.name = "table-open-cell",
               .dialog = nullptr,
               .synced = false,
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
               .synced = false,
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
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openTableDialog(screen, u"csvFormatSheet"_s);
                   }},
    ScreenSpec{.name = "table-convert",
               .dialog = "csvConvertDialog",
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openTableDialog(screen, u"csvConvertDialog"_s);
                   }},
    ScreenSpec{.name = "table-over-the-limit",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &fixture) {
                     return writeLargeTable(fixture) &&
                            openTable(screen, u"large.csv"_s) &&
                            shows(screen, u"csvTooLarge"_s);
                   }},
#endif
#ifdef QTZETTEL_FORMAT_PDF
    ScreenSpec{.name = "pdf",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return openOutlinePdf(screen); }},
    ScreenSpec{.name = "pdf-find",
               .dialog = nullptr,
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return findInPdf(screen); }},
    ScreenSpec{.name = "pdf-outline",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openOutlinePdf(screen) &&
                            showRightPanelTab(screen, 0) &&
                            listShows(screen, u"pdfOutlineList"_s);
                   }},
    ScreenSpec{.name = "pdf-pages",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openOutlinePdf(screen) &&
                            showRightPanelTab(screen, 1) &&
                            listShows(screen, u"pdfPagesList"_s);
                   }},
    ScreenSpec{.name = "pdf-password",
               .dialog = "pdfPasswordDialog",
               .synced = false,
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
               .synced = false,
               .show = [](Screen screen,
                          const Fixture &) { return askPdfLink(screen); }},
    ScreenSpec{.name = "pdf-broken",
               .dialog = nullptr,
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openPdf(screen, u"Projects/broken.pdf"_s, [screen] {
                       const auto *problem = named(screen, u"pdfProblem"_s);
                       return problem != nullptr && problem->isVisible();
                     });
                   }},
#endif
    ScreenSpec{.name = "rename",
               .dialog = "noteRenameDialog",
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openNoteDialog(screen, u"noteRenameDialog"_s);
                   }},
    ScreenSpec{.name = "delete",
               .dialog = "noteDeleteDialog",
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openNoteDialog(screen, u"noteDeleteDialog"_s);
                   }},
    ScreenSpec{.name = "note-info",
               .dialog = "noteInfoDialog",
               .synced = false,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openNoteDialog(screen, u"noteInfoDialog"_s);
                   }},
    ScreenSpec{.name = "sync-stopped",
               .dialog = "syncStoppedDialog",
               .synced = true,
               .show =
                   [](Screen screen, const Fixture &) {
                     return openDialog(screen, u"syncStoppedDialog"_s);
                   }},
    ScreenSpec{.name = "host-key",
               .dialog = "hostKeyDialog",
               .synced = false,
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
                                 u"searchChips"_s};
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
}

void tst_Screens::eachScreenLoadsWithNoWarning_data() { addScreenRows(false); }

void tst_Screens::eachScreenLoadsWithNoWarning() {
  QFETCH(int, screen);
  const ScreenSpec &spec = screens.at(static_cast<size_t>(screen));
  const Fixture fixture(spec.synced);
  QVERIFY(fixture.isValid());
  App app(fixture.data());
  QVERIFY(showScreen(app, fixture, spec, looks.front()));
}

void tst_Screens::noItemIsWiderThanTheWindowAt360_data() {
  addScreenRows(false);
}

void tst_Screens::noItemIsWiderThanTheWindowAt360() {
  QFETCH(int, screen);
  const ScreenSpec &spec = screens.at(static_cast<size_t>(screen));
  const Fixture fixture(spec.synced);
  QVERIFY(fixture.isValid());
  App app(fixture.data());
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
  const Fixture fixture(spec.synced);
  QVERIFY(fixture.isValid());
  App app(fixture.data());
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
    if (name != "viewer" && name != "image" && name != "table" &&
        name != "pdf" && name != "pdf-find" && name != "pdf-link") {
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
  const Fixture fixture(spec.synced);
  QVERIFY(fixture.isValid());
  App app(fixture.data());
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
  const Fixture fixture(false);
  QVERIFY(fixture.isValid());
  App app(fixture.data());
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
  const Fixture fixture(spec.synced);
  QVERIFY(fixture.isValid());
  App app(fixture.data());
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
