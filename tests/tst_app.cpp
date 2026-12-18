#include "appconfiguration.h"
#include "appdata.h"
#include "apppaths.h"
#include "appwindow.h"
#include "editoractions.h"
#ifdef QTZETTEL_FORMAT_CSV
#include "csvsession.h"
#endif
#ifdef QTZETTEL_FAKE_FORMAT
#include "fakeformat.h"
#endif
#include "githubcontroller.h"
#include "githubtesting.h"
#include "gitlibrary.h"
#include "gitrepository.h"
#include "gittesting.h"
#include "importcontroller.h"
#include "keylistmodel.h"
#include "keymanager.h"
#include "knownhosts.h"
#include "notedocumentmodel.h"
#include "noteformats.h"
#include "notelistmodel.h"
#include "repositoryregistry.h"
#include "searchresultmodel.h"
#include "secretstore.h"
#include "sshkeys.h"
#include "synccontroller.h"
#include "syncservice.h"
#include "testhelpers.h"
#include "textkey.h"
#include "timer.h"
#include "workspace.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QList>
#include <QMetaMethod>
#include <QMetaObject>
#include <QMimeData>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPointer>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QUrl>
#include <QUuid>
#include <QVariant>
#include <QtQuickTest/quicktest.h>

#include <algorithm>
#include <expected>
#include <fcntl.h>
#include <memory>
#include <optional>
#include <sys/stat.h>
#include <tuple>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// Sends the Back key of Android to `window`. True when the app took it; else
// Android leaves the app.
bool pressBack(QQuickWindow *window) {
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Back, Qt::NoModifier);
  QCoreApplication::sendEvent(window, &press);
  QKeyEvent release(QEvent::KeyRelease, Qt::Key_Back, Qt::NoModifier);
  QCoreApplication::sendEvent(window, &release);
  return press.isAccepted();
}

// True while a popup of `window` shows, also during its transition.
bool popupShows(const QQuickWindow *window) {
  const QList<QQuickItem *> layers = window->contentItem()->childItems();
  for (const QQuickItem *layer : layers) {
    if (qstrcmp(layer->metaObject()->className(), "QQuickOverlay") == 0) {
      const QList<QQuickItem *> items = layer->childItems();
      return std::ranges::any_of(
          items, [](const QQuickItem *item) { return item->isVisible(); });
    }
  }
  return false;
}

// The objectName of the item with the active focus of `window`, or of the
// nearest named item above it.
QString focusName(const QQuickWindow *window) {
  for (const QQuickItem *item = window->activeFocusItem(); item != nullptr;
       item = item->parentItem()) {
    if (!item->objectName().isEmpty()) {
      return item->objectName();
    }
  }
  return {};
}

// True when the active focus of `window` is in the item `name`.
bool focusIsIn(const QQuickWindow *window, const QString &name) {
  for (const QQuickItem *item = window->activeFocusItem(); item != nullptr;
       item = item->parentItem()) {
    if (item->objectName() == name) {
      return true;
    }
  }
  return false;
}

// The delegate of row `index` of the view `list`, once the view made it, or
// null. A view makes its delegates when it lays out, after a change of its
// count.
QQuickItem *rowAt(QQuickItem *list, int index) {
  QQuickItem *row = nullptr;
  std::ignore = QTest::qWaitFor([list, index, &row] {
    QMetaObject::invokeMethod(list, "itemAtIndex",
                              Q_RETURN_ARG(QQuickItem *, row),
                              Q_ARG(int, index));
    return row != nullptr;
  });
  return row;
}

// The visible items of `root` and below it, without the content of an item
// that clips it.
QList<QQuickItem *> unclippedTree(QQuickItem *root) {
  QList<QQuickItem *> items{root};
  for (qsizetype next = 0; next < items.size(); ++next) {
    if (items.at(next)->clip() && next > 0) {
      continue;
    }
    const QList<QQuickItem *> children = items.at(next)->childItems();
    for (QQuickItem *child : children) {
      if (child->isVisible()) {
        items.append(child);
      }
    }
  }
  return items;
}

// The view of the viewer, after `app` opens the note at `path`.
QQuickItem *viewOfNote(App &app, const QQuickWindow *window,
                       const QString &path) {
  if (!QTest::qWaitFor(
          [&app] { return !app.workspace().repositoryId().isEmpty(); })) {
    return nullptr;
  }
  app.workspace().setDocumentPath(path);
  if (!QTest::qWaitFor([&app, &path] {
        return app.session() != nullptr && app.session()->path() == path;
      })) {
    return nullptr;
  }
  return window->findChild<QQuickItem *>(u"markdownView"_s);
}

// Scrolls the Flickable `view` as far as it goes toward `item`, as a user
// does.
void scrollTo(QQuickItem *view, const QQuickItem *item) {
  auto *content = view->property("contentItem").value<QQuickItem *>();
  const qreal top = item->mapToItem(content, QPointF()).y();
  const qreal bottom =
      view->property("contentHeight").toReal() - view->height();
  view->setProperty("contentY", std::clamp(top, 0.0, std::max(bottom, 0.0)));
}

// The row of the viewer `view` at the top of its area.
int topRow(QQuickItem *view) {
  int row = -1;
  QMetaObject::invokeMethod(
      view, "indexAt", Q_RETURN_ARG(int, row), Q_ARG(qreal, 1.0),
      Q_ARG(qreal, view->property("contentY").toReal() +
                       view->property("topMargin").toReal() + 1.0));
  return row;
}

// The text of a note of `count` paragraphs, each with `word` and its number.
QByteArray paragraphs(QByteArrayView word, int count) {
  QByteArray text;
  for (int number = 0; number < count; ++number) {
    text += word;
    text += ' ' + QByteArray::number(number) + "\n\n";
  }
  return text;
}

// The visible items named `name` of `root` and below it, from the top.
QList<QQuickItem *> itemsNamed(QQuickItem *root, const QString &name) {
  QList<QQuickItem *> items = visibleTree(root);
  items.removeIf(
      [&name](const QQuickItem *item) { return item->objectName() != name; });
  std::ranges::sort(items, {},
                    [](const QQuickItem *item) { return sceneRect(item).y(); });
  return items;
}

// The text of the editor, after `app` opens the note at `path` in edit mode.
QQuickItem *editorOfNote(App &app, QQuickWindow *window, const QString &path) {
  if (viewOfNote(app, window, path) == nullptr) {
    return nullptr;
  }
  auto *button = window->findChild<QQuickItem *>(u"editButton"_s);
  auto *text = window->findChild<QQuickItem *>(u"editorText"_s);
  if (button == nullptr || text == nullptr) {
    return nullptr;
  }
  click(window, button);
  return QTest::qWaitFor([text] { return text->hasActiveFocus(); }) ? text
                                                                    : nullptr;
}

// The key sequences of the Shortcut `shortcut`, each once.
QList<QKeySequence> sequencesOf(const QObject *shortcut) {
  QList<QKeySequence> sequences;
  QVariantList values = shortcut->property("sequences").toList();
  if (values.isEmpty()) {
    values.append(shortcut->property("sequence"));
  }
  for (const QVariant &value : std::as_const(values)) {
    if (value.typeId() == QMetaType::QString) {
      sequences.append(QKeySequence::fromString(value.toString()));
    } else if (value.isValid()) {
      sequences.append(QKeySequence::keyBindings(
          static_cast<QKeySequence::StandardKey>(value.toInt())));
    }
  }
  sequences.removeIf([](const QKeySequence &key) { return key.isEmpty(); });
  std::ranges::sort(sequences);
  sequences.erase(std::ranges::unique(sequences).begin(), sequences.end());
  return sequences;
}

// The visible item named `name` below `root` whose property `actionId` is
// `action`, or null.
QQuickItem *buttonOf(QQuickItem *root, const QString &name,
                     EditorActions::Action action) {
  const QList<QQuickItem *> items = itemsNamed(root, name);
  const auto found =
      std::ranges::find_if(items, [action](const QQuickItem *item) {
        return item->property("actionId").toInt() == static_cast<int>(action);
      });
  return found == items.cend() ? nullptr : *found;
}

// The rows of the group `group` of the attributes of the sidebar, as
// "name count".
QStringList attributeRows(QQuickItem *sidebar, const QString &group) {
  QStringList rows;
  const QList<QQuickItem *> items = itemsNamed(sidebar, u"attributeRow"_s);
  for (const QQuickItem *item : items) {
    if (item->property("group").toString() == group) {
      rows.append(item->property("name").toString() + u' ' +
                  item->property("count").toString());
    }
  }
  return rows;
}

// The texts of the parts of the breadcrumb, from the root.
QStringList breadcrumbTexts(QQuickItem *breadcrumb) {
  QList<QQuickItem *> parts = visibleTree(breadcrumb);
  parts.removeIf([](const QQuickItem *item) {
    return item->objectName() != u"breadcrumbPart"_s;
  });
  std::ranges::sort(parts, {},
                    [](const QQuickItem *part) { return sceneRect(part).x(); });
  QStringList texts;
  texts.reserve(parts.size());
  for (const QQuickItem *part : std::as_const(parts)) {
    texts.append(part->property("text").toString());
  }
  return texts;
}

// The item of `items` whose text is `text`, or null.
QQuickItem *itemWithText(const QList<QQuickItem *> &items,
                         const QString &text) {
  const auto found =
      std::ranges::find_if(items, [&text](const QQuickItem *item) {
        return item->property("text").toString() == text;
      });
  return found == items.cend() ? nullptr : *found;
}

// True when the text item `text` shows its text as it is, and not as markup.
bool showsAsText(const QQuickItem *text) {
  const QFontMetricsF metrics(text->property("font").value<QFont>());
  const qreal width =
      metrics.horizontalAdvance(text->property("text").toString());
  return qAbs(text->property("contentWidth").toReal() - width) < 0.5;
}

// A point of the first link of the text item `text`, in the scene.
std::optional<QPoint> linkPoint(QQuickItem *text) {
  constexpr int step = 4;
  for (int top = step / 2; top < static_cast<int>(text->height());
       top += step) {
    for (int left = step / 2; left < static_cast<int>(text->width());
         left += step) {
      QString link;
      QMetaObject::invokeMethod(text, "linkAt", Q_RETURN_ARG(QString, link),
                                Q_ARG(qreal, left), Q_ARG(qreal, top));
      if (!link.isEmpty()) {
        return text->mapToScene(QPointF(left, top)).toPoint();
      }
    }
  }
  return std::nullopt;
}

// Clicks the first link of the text item `text`.
bool clickLink(QQuickWindow *window, QQuickItem *text) {
  // A layout that waits for its polish still moves the text.
  if (!QQuickTest::qWaitForPolish(window)) {
    return false;
  }
  const std::optional<QPoint> point = linkPoint(text);
  if (point) {
    QTest::mouseClick(window, Qt::LeftButton, {}, *point);
  }
  return point.has_value();
}

// A PDF file of `pages` blank pages.
QByteArray blankPdf(int pages) {
  QByteArray bytes;
  QBuffer buffer(&bytes);
  if (buffer.open(QIODevice::WriteOnly)) {
    QPdfWriter writer(&buffer);
    writer.setPageSize(QPageSize(QPageSize::A5));
    QPainter painter(&writer);
    for (int page = 1; page < pages; ++page) {
      writer.newPage();
    }
  }
  return bytes;
}

// The bytes of the file of the resources at `path`.
QByteArray resourceBytes(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The page from 0 that the PDF view of `window` shows, or -1.
int pdfPageOf(const QQuickWindow *window) {
  const auto *state = window->findChild<QObject *>(u"pdfViewState"_s);
  return state != nullptr ? state->property("currentPage").toInt() : -1;
}

// The results of the search of the notes list of `window`.
SearchResultModel *searchResultsOf(const QQuickWindow *window) {
  const auto *search = window->findChild<QObject *>(u"search"_s);
  return search == nullptr
             ? nullptr
             : search->property("results").value<SearchResultModel *>();
}

// A sparse file of 120 MiB at `path`, over the limit of IMP-04.
bool writeLargeFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) &&
         file.resize(qint64{120} * 1024 * 1024);
}

// The indicator item `name` of the search field of `window`.
QQuickItem *searchIndicator(const QQuickWindow *window, const char *name) {
  const auto *field = window->findChild<QQuickItem *>(u"searchField"_s);
  const auto *button =
      field == nullptr ? nullptr : field->property(name).value<QObject *>();
  return button == nullptr
             ? nullptr
             : button->property("indicator").value<QQuickItem *>();
}

} // namespace

// Takes the URLs that the app asks the system to open.
class UrlCatcher : public QObject {
  Q_OBJECT

public:
  [[nodiscard]] const QList<QUrl> &urls() const { return m_urls; }

public Q_SLOTS:
  void open(const QUrl &url) { m_urls.append(url); }

private:
  QList<QUrl> m_urls;
};

class tst_App : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void mainWindowLoadsWithoutWarnings();
  void storageKitImportsAtRunTime();
  void noteStaysOpenWhenTheWindowGetsNarrow();
  void sidebarIsADrawerUnder900();
  void menuButtonOpensTheSidebar();
  void rightPanelIsAColumnFrom1200();
  void toolBarsOfThePanesLineUp_data();
  void toolBarsOfThePanesLineUp();
  void drawerClosesWhenItsPanelBecomesAColumn_data();
  void drawerClosesWhenItsPanelBecomesAColumn();
  void noteTitleShowsMarkupAsText();
  void rowTextFollowsItsItem();
  void breadcrumbFollowsTheFolder();
  void listAt390HasNoHorizontalOverflow();
  void secondTapOnASelectedNoteDeselectsIt();
  void rightClickOnNewRepositoryCreatesOneAtOnce();
  void tagRowsShowTheirCounts();
  void tapOnAnAttributeValueAsksForASearch();
  void bookmarkedNoteShowsInTheSidebar();
  void firstStartOpensTheIntroductionNote();
  void startOpensTheLastNote();
  void formSavesEachEditedField();
  void pickerWithAFailedLoadOffersNoTarget();
  void rowMenuActsOnItsRowAfterAReload();
  void deleteAfterAClickActsOnTheClickedRow();
  void pinButtonFollowsThePinOfTheSelection();
  void dialogKeepsItsFieldsWhenTheWindowGetsNarrow();
  void layoutMenuKeepsTheRowTextWhenTheLayoutChanges();
  void returnDuringASelectionTogglesTheRow();
  void bookmarkInTheDrawerShowsItsNote();
  void listShortcutsSleepUnderAPage();
  void binLineKeepsAPercentOfTheFolder();
  void attributeGroupShowsMarkupAsText();
  void startChoiceShowsMarkupAsText();
  void pickerShowsMarkupOfARepositoryAsText();
  void longCodeLineDoesNotWidenThePage();
  void longNoteCreatesOnlyTheVisibleDelegates();
  void negativeImageWidthShowsTheNaturalWidth();
  void openedNoteStartsAtItsTop();
  void linkWithAHeadingScrollsToIt();
  void missingNoteLinkOffersToCreate();
  void linkToATableOpensIt();
  void imageTapAsksTheSystemToOpenIt();
  void outlineTapScrollsToTheHeading();
  void secondTapOnAHeadingScrollsAgain();
  void conflictMessageShowsAfterTheViewIsGone();
  void panelKeepsItsTabAcrossWidthClasses();
  void informationShowsTheCountsOfTheNote();
  void renameKeepsThePlaceInTheNote();
  void taskTapKeepsThePlaceInATallRow();
  void taskOfAnImageShowsItsCheckbox();
  void folderLinkToTheShownFolderShowsTheList();
  void resizeKeepsTheImageShown();
  void findShortcutSleepsUnderAPage();
  void backlinkInTheDrawerClosesTheDrawer();
  void longPressOnALinkOnlyShowsItsMenu_data();
  void longPressOnALinkOnlyShowsItsMenu();
  void touchTapOpensNoMenu_data();
  void touchTapOpensNoMenu();
  void textTypedBeforeACloseIsSaved();
  void coloringOffRemovesAllFormats();
  void eachActionIsOneUndoStep();
  void groupOpensItsMembers();
  void noTwoActionsShareAKey();
  void notePickerOffersToCreateAMissingNote();
  void escapeLeavesTheTypedText();
  void viewTakesTheSavedTextOnlyWhenItShows();
  void typedTextAloneStartsNoSearch();
  void attributeValueFromTheSidebarStartsASearch();
  void tagTapInANoteStartsASearch();
  void queryErrorShowsAMessage();
  void closeGivesTheFolderBack();
  void searchAt390FitsTheWindow();
  void searchIndicatorStartsTheSearch();
  void clearIndicatorClearsTheSearchedText();
  void networkErrorEndsTheRunningState();
  void failedCloneLeavesNoRepository();
  void refusedCloneUrlOpensNoProgress();
  void syncButtonIsDisabledWithNoRemote();
  void connectClearsTheToken();
  void resetShowsItsFilesFirst();
  void resetButtonOpensOneDialog();
  void pullOnTheListStartsASyncWithItsTriggerOn();
  void cancelledCloneLeavesNoRepository();
  void pickerAsksForATokenWithNoAccount();
  void filterNarrowsTheList();
  void publishSetsTheRemoteAndPushes();
  void failedPublishLeavesNoRemote();
  void syncAfterSignOutAsksForAToken();
  void signOutDuringASignInWins();
  void lostTokenSignsOut_data();
  void lostTokenSignsOut();
  void titleOfACloneIsFree();
  void cancelledCreateLeavesNoRepository();
  void cloneDialogTakesTheCommitterOfTheAccount();
  void setupFormFollowsTheUrlKind();
  void hostKeyDialogShowsTheFingerprint();
  void sshKeyChangesOnTheSyncPage();
  void switchToAManagedKeyRemovesThePastedKey();
  void failedSaveOfAKeySwitchKeepsThePastedKey();
  void secondHostKeyQuestionWaitsForItsAnswer();
  void importDialogForgetsTheKey();
  void removeTakesTheKeyThatTheDialogNamed();
  void largeFileAsksFirst();
  void answerWithoutThemKeepsAnAllowedFile();
  void importQuestionClosesWithItsImport();
  void dropOnAFolderGoesIntoIt();
  void saveRunsDuringAnImport();
  void importedNoteIsInTheSearch();
  void importedPdfIsInTheSearch();
  void linkGoesToItsPage();
  void searchResultOpensAtItsMatch();
  void returnOnATableGivesItTheKeys();
  void tabReachesTheSidebarAndTheNoteList();
  void tapOnARowAt360GivesTheViewTheKeys();
  void equalKeyZoomsTheNoteIn();
  void backKeyGoesBackOneStepAt360();
  void returnOnAFileOfAnotherTypeKeepsTheKeysInTheList();
  void listTakesTheKeysBackWhenTheNoteClosesAt360();
  void backKeyGoesUpOneFolder();
  void backKeyClosesTheLinkPicker();
  void backKeyLeavesFocusMode();
  void backKeyPressedTwiceBeforeItsReleaseTakesOneStep();
  void backKeyActsAfterTheWindowLostARelease();
  void backKeyTakesAReleaseWhosePressItDidNotGet();
  void heldBackKeyTakesOneStepAndKeepsTheApp();

private:
  GitLibrary m_gitLibrary;
  QTemporaryDir m_emptyGitConfiguration;
};

void tst_App::initTestCase() {
  QQuickStyle::setStyle(u"QtUiLib"_s);
  QVERIFY(m_emptyGitConfiguration.isValid());
  QVERIFY(isolateGitConfiguration(m_emptyGitConfiguration.path()));
}

void tst_App::init() { failOnUnexpectedWarnings(); }

void tst_App::mainWindowLoadsWithoutWarnings() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QVERIFY(app.load({1100, 720}));
}

void tst_App::storageKitImportsAtRunTime() {
  QQmlEngine engine;
  QQmlComponent component(&engine);
  component.setData(
      "import QtQml\nimport StorageKit\nQtObject { property var storage: Storage }"_ba,
      QUrl());
  QVERIFY2(component.isReady(), qPrintable(component.errorString()));
}

void tst_App::noteStaysOpenWhenTheWindowGetsNarrow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *notesList = window->findChild<QQuickItem *>(u"notesList"_s);
  auto *notePane = window->findChild<QQuickItem *>(u"documentPane"_s);
  QVERIFY(notesList);
  QVERIFY(notePane);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setDocumentPath(u"note.md"_s);
  QTRY_COMPARE(app.workspace().documentPath(), u"note.md"_s);

  window->resize(390, 844);
  QTRY_COMPARE(sceneRect(notePane).width(), 390.0);
  QVERIFY(notePane->isVisible());
  QVERIFY(!notesList->isVisible());
  QCOMPARE(app.workspace().documentPath(), u"note.md"_s);
}

void tst_App::sidebarIsADrawerUnder900() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  auto *notesList = window->findChild<QQuickItem *>(u"notesList"_s);
  QVERIFY(sidebar);
  QVERIFY(notesList);

  QVERIFY(!sidebar->isVisible());
  QCOMPARE(sceneRect(notesList).left(), 0.0);
  QCOMPARE(sceneRect(notesList).width(), 390.0);
}

void tst_App::menuButtonOpensTheSidebar() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *menuButton = window->findChild<QQuickItem *>(u"menuButton"_s);
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(menuButton);
  QVERIFY(sidebar);

  click(window, menuButton);
  QTRY_VERIFY(sidebar->isVisible());
  QTRY_COMPARE(sceneRect(sidebar).left(), 0.0);
}

void tst_App::rightPanelIsAColumnFrom1200() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *rightPanel = window->findChild<QQuickItem *>(u"rightPanel"_s);
  auto *notePane = window->findChild<QQuickItem *>(u"documentPane"_s);
  QVERIFY(rightPanel);
  QVERIFY(notePane);

  QVERIFY(rightPanel->isVisible());
  const QRectF panel = sceneRect(rightPanel);
  QCOMPARE(panel.right(), 1280.0);
  QCOMPARE_LE(sceneRect(notePane).right(), panel.left());
}

void tst_App::toolBarsOfThePanesLineUp_data() {
  QTest::addColumn<QSize>("size");
  QTest::newRow("menu button shown") << QSize(800, 600);
  QTest::newRow("both buttons hidden") << QSize(1280, 800);
}

void tst_App::toolBarsOfThePanesLineUp() {
  QFETCH(QSize, size);
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load(size);
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *notesList = window->findChild<QQuickItem *>(u"notesList"_s);
  auto *notePane = window->findChild<QQuickItem *>(u"documentPane"_s);
  QVERIFY(notesList);
  QVERIFY(notePane);
  auto *listBar = notesList->property("header").value<QQuickItem *>();
  auto *noteBar = notePane->property("header").value<QQuickItem *>();
  QVERIFY(listBar);
  QVERIFY(noteBar);

  QCOMPARE(listBar->height(), noteBar->height());
}

void tst_App::drawerClosesWhenItsPanelBecomesAColumn_data() {
  QTest::addColumn<int>("width");
  QTest::addColumn<QByteArray>("flag");
  QTest::addColumn<QString>("drawer");
  QTest::newRow("sidebar") << 800 << "sidebarOpen"_ba << u"sidebarDrawer"_s;
  QTest::newRow("right panel")
      << 1100 << "rightPanelOpen"_ba << u"rightDrawer"_s;
}

void tst_App::drawerClosesWhenItsPanelBecomesAColumn() {
  QFETCH(int, width);
  QFETCH(QByteArray, flag);
  QFETCH(QString, drawer);
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({width, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  auto *popup = window->findChild<QObject *>(drawer);
  QVERIFY(shell);
  QVERIFY(popup);
  QVERIFY(shell->setProperty(flag.constData(), true));
  QTRY_VERIFY(popup->property("opened").toBool());

  window->resize(1280, 800);
  QTRY_VERIFY(!popup->property("visible").toBool());
  QVERIFY(!shell->property(flag.constData()).toBool());
}

void tst_App::noteTitleShowsMarkupAsText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "---\ntitle: <b>x</b>\n---\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *title = window->findChild<QQuickItem *>(u"documentTitle"_s);
  QVERIFY(title);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setDocumentPath(u"note.md"_s);
  const QString text = u"<b>x</b>"_s;
  QTRY_COMPARE(title->property("text").toString(), text);

  const QFontMetricsF metrics(title->property("font").value<QFont>());
  QCOMPARE(title->property("contentWidth").toReal(),
           metrics.horizontalAdvance(text));
}

void tst_App::rowTextFollowsItsItem() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"2026 plan.md"_s, "# Budget\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  const auto rowTitle = [list] {
    QQuickItem *row = rowAt(list, 0);
    auto *title = row ? row->findChild<QQuickItem *>(u"rowTitle"_s) : nullptr;
    return title ? title->property("text").toString() : QString();
  };
  QCOMPARE(rowTitle(), u"Budget"_s);

  app.configuration().setRowText(AppConfiguration::RowText::FileName);

  QTRY_COMPARE(rowTitle(), u"2026 plan.md"_s);
}

void tst_App::breadcrumbFollowsTheFolder() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Projects/plan.md"_s, "# Plan\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  auto *breadcrumb = window->findChild<QQuickItem *>(u"breadcrumb"_s);
  QVERIFY(list);
  QVERIFY(breadcrumb);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  QCOMPARE(breadcrumbTexts(breadcrumb), QStringList{u"Notes"_s});
  QQuickItem *folderRow = rowAt(list, 0);
  QVERIFY(folderRow);

  click(window, folderRow);

  QTRY_COMPARE(breadcrumbTexts(breadcrumb),
               (QStringList{u"Notes"_s, u"Projects"_s}));
}

void tst_App::listAt390HasNoHorizontalOverflow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QByteArray word(90, 'w');
  QVERIFY(data.put(*repository, QString::fromLatin1(word) + u"/inner.md"_s,
                   "# Inner\n"));
  QVERIFY(data.put(*repository, u"long.md"_s,
                   "# " + word + "\n\n" + word + ' ' + word + '\n'));
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 2);

  for (int index = 0; index < 2; ++index) {
    QQuickItem *row = rowAt(list, index);
    QVERIFY(row);
    const QList<QQuickItem *> items = visibleTree(row);
    for (QQuickItem *item : items) {
      QVERIFY2(sceneRect(item).right() <= 390.0,
               qPrintable(u"%1 of row %2 ends at %3"_s.arg(
                   QString::fromLatin1(item->metaObject()->className()),
                   QString::number(index),
                   QString::number(sceneRect(item).right()))));
    }
  }
}

void tst_App::secondTapOnASelectedNoteDeselectsIt() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  QStyleHints *hints = QGuiApplication::styleHints();
  const int holdInterval = hints->mousePressAndHoldInterval();
  const auto restoreInterval = qScopeGuard([hints, holdInterval] {
    hints->setMousePressAndHoldInterval(holdInterval);
  });
  hints->setMousePressAndHoldInterval(100);
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  auto *notes = list->property("model").value<NoteListModel *>();
  QQuickItem *row = rowAt(list, 0);
  QVERIFY(notes);
  QVERIFY(row);
  const QPoint center = row->mapToScene(row->boundingRect().center()).toPoint();

  QTest::mousePress(window, Qt::LeftButton, {}, center);
  QTRY_COMPARE(notes->selectionCount(), 1);
  QTest::mouseRelease(window, Qt::LeftButton, {}, center);
  QCOMPARE(notes->selectionCount(), 1);
  // Away from the press, so that the click is no double click.
  QTest::mouseClick(window, Qt::LeftButton, {}, center + QPoint(40, 0));

  QTRY_COMPARE(notes->selectionCount(), 0);
  QCOMPARE(app.workspace().documentPath(), QString());
}

void tst_App::rightClickOnNewRepositoryCreatesOneAtOnce() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_COMPARE(app.workspace().repositories().size(), 1);
  auto *entry = window->findChild<QQuickItem *>(u"repositoriesEntry"_s);
  QVERIFY(entry);
  click(window, entry);
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  QVERIFY(pages);
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());
  auto *button = window->findChild<QQuickItem *>(u"newRepositoryButton"_s);
  QVERIFY(button);

  QTest::mouseClick(
      window, Qt::RightButton, {},
      button->mapToScene(button->boundingRect().center()).toPoint());

  QTRY_COMPARE(app.workspace().repositories().size(), 2);
  QCOMPARE(app.workspace().repositories().constLast().title, u"Notes 2"_s);
  QVERIFY(!window->findChild<QQuickItem *>(u"repositoryForm"_s));
}

void tst_App::tagRowsShowTheirCounts() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\n#idea #draft\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n#idea\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(sidebar);
  QTRY_COMPARE(attributeRows(sidebar, u"Tags"_s),
               (QStringList{u"draft 1"_s, u"idea 2"_s}));

  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n#draft #plan\n"));
  app.workspace().refresh();

  QTRY_COMPARE(attributeRows(sidebar, u"Tags"_s),
               (QStringList{u"draft 2"_s, u"idea 1"_s, u"plan 1"_s}));
}

void tst_App::tapOnAnAttributeValueAsksForASearch() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\n#idea\n"));
  App app(data);
  QSignalSpy searches(&app.workspace(), &Workspace::searchRequested);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(sidebar);
  QTRY_COMPARE(attributeRows(sidebar, u"Tags"_s), QStringList{u"idea 1"_s});

  click(window, itemsNamed(sidebar, u"attributeRow"_s).constFirst());

  QTRY_COMPARE(searches.count(), 1);
  QCOMPARE(searches.constFirst(), (QVariantList{u"tags"_s, u"idea"_s}));
}

void tst_App::bookmarkedNoteShowsInTheSidebar() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Folder/marked.md"_s,
                   "---\nbookmark: true\n---\n# Marked\n"));
  QVERIFY(data.put(*repository, u"plain.md"_s, "# Plain\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(sidebar);

  const auto bookmarks = [sidebar] {
    QStringList titles;
    const QList<QQuickItem *> rows = itemsNamed(sidebar, u"bookmarkRow"_s);
    titles.reserve(rows.size());
    for (const QQuickItem *row : rows) {
      titles.append(row->property("title").toString());
    }
    return titles;
  };
  QTRY_COMPARE(bookmarks(), QStringList{u"Marked"_s});
}

void tst_App::firstStartOpensTheIntroductionNote() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *title = window->findChild<QQuickItem *>(u"documentTitle"_s);
  QVERIFY(title);

  QTRY_COMPARE(app.workspace().documentPath(), u"Welcome.md"_s);
  QTRY_COMPARE(title->property("text").toString(), u"Welcome"_s);
}

void tst_App::startOpensTheLastNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"a.md"_s, "# A\n"));
  QVERIFY(data.put(*archive, u"b.md"_s, "# B\n"));
  const QString archiveId = archive->id.toString(QUuid::WithoutBraces);
  {
    Workspace earlier(data.path(), noteFormats(), thursdayMorning);
    QTRY_VERIFY(!earlier.repositoryId().isEmpty());
    earlier.setRepositoryId(archiveId);
    QTRY_COMPARE(earlier.repositoryId(), archiveId);
    earlier.setDocumentPath(u"b.md"_s);
    QTRY_COMPARE(earlier.documentPath(), u"b.md"_s);
  }

  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));

  QTRY_COMPARE(app.workspace().repositoryId(), archiveId);
  QTRY_COMPARE(app.workspace().documentPath(), u"b.md"_s);
}

void tst_App::formSavesEachEditedField() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  auto *entry = window->findChild<QQuickItem *>(u"repositoriesEntry"_s);
  QVERIFY(pages);
  QVERIFY(entry);
  click(window, entry);
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());
  QTRY_COMPARE(itemsNamed(pages, u"repositoryRow"_s).size(), 1);
  click(window, itemsNamed(pages, u"repositoryRow"_s).constFirst());
  QTRY_COMPARE(pages->property("depth").toInt(), 3);
  QTRY_VERIFY(!pages->property("busy").toBool());
  auto *title = window->findChild<QQuickItem *>(u"repositoryTitle"_s);
  auto *extension = window->findChild<QQuickItem *>(u"repositoryExtension"_s);
  auto *save = window->findChild<QQuickItem *>(u"saveRepositoryButton"_s);
  QVERIFY(title);
  QVERIFY(extension);
  QVERIFY(save);
  QTRY_COMPARE(title->property("text").toString(), u"Notes"_s);

  QVERIFY(title->setProperty("text", u"Diary"_s));
  QVERIFY(extension->setProperty("text", u"txt"_s));
  click(window, save);

  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  const Repository saved = app.workspace().repositories().constFirst();
  QCOMPARE(saved.title, u"Diary"_s);
  QCOMPARE(saved.properties.extension, u"txt"_s);
}

void tst_App::pickerWithAFailedLoadOffersNoTarget() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"a.md"_s, "# A\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  auto *picker = window->findChild<QQuickItem *>(u"destinationPicker"_s);
  auto *repositoryBox =
      window->findChild<QQuickItem *>(u"destinationRepository"_s);
  auto *toast = window->findChild<QObject *>(u"toast"_s);
  QVERIFY(list);
  QVERIFY(picker);
  QVERIFY(repositoryBox);
  QVERIFY(toast);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  QVERIFY(QDir(data.filePath(*archive, QString())).removeRecursively());
  QVERIFY(picker->setProperty("paths", QStringList{u"a.md"_s}));
  QVERIFY(QMetaObject::invokeMethod(picker, "open"));
  QTRY_VERIFY(picker->property("opened").toBool());

  QVERIFY(repositoryBox->setProperty("currentIndex", 1));
  QVERIFY(QMetaObject::invokeMethod(repositoryBox, "activated", Q_ARG(int, 1)));

  QTRY_VERIFY(toast->property("opened").toBool());
  QVERIFY(!picker->property("acceptEnabled").toBool());
}

void tst_App::rowMenuActsOnItsRowAfterAReload() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QDateTime start = thursdayMorning();
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", start.addDays(1)));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n", start));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  auto *menu = window->findChild<QObject *>(u"rowMenu"_s);
  auto *deleteItem = window->findChild<QObject *>(u"deleteRowItem"_s);
  QVERIFY(list);
  QVERIFY(menu);
  QVERIFY(deleteItem);
  QTRY_COMPARE(list->property("count").toInt(), 2);
  const QQuickItem *rowOfB = rowAt(list, 1);
  QVERIFY(rowOfB);
  QTest::mouseClick(
      window, Qt::RightButton, {},
      rowOfB->mapToScene(rowOfB->boundingRect().center()).toPoint());
  QTRY_VERIFY(menu->property("opened").toBool());

  QVERIFY(data.put(*repository, u"c.md"_s, "# C\n", start.addDays(2)));
  app.workspace().refresh();
  QTRY_COMPARE(list->property("count").toInt(), 3);
  QVERIFY(QMetaObject::invokeMethod(deleteItem, "triggered"));

  QTRY_COMPARE(list->property("count").toInt(), 2);
  QVERIFY(!QFile::exists(data.filePath(*repository, u"b.md"_s)));
  QVERIFY(QFile::exists(data.filePath(*repository, u"a.md"_s)));
}

void tst_App::deleteAfterAClickActsOnTheClickedRow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  for (int number = 0; number < 5; ++number) {
    QVERIFY(data.put(*repository, u"n%1.md"_s.arg(number), "# N\n",
                     thursdayMorning().addDays(-number)));
  }
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 5);
  QQuickItem *fifth = rowAt(list, 4);
  QVERIFY(fifth);
  click(window, fifth);
  QTRY_COMPARE(app.workspace().documentPath(), u"n4.md"_s);

  QTest::keyClick(window, Qt::Key_Delete);

  QTRY_COMPARE(list->property("count").toInt(), 4);
  QVERIFY(!QFile::exists(data.filePath(*repository, u"n4.md"_s)));
  QVERIFY(QFile::exists(data.filePath(*repository, u"n0.md"_s)));
}

void tst_App::pinButtonFollowsThePinOfTheSelection() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  auto *pin = window->findChild<QQuickItem *>(u"pinSelection"_s);
  QVERIFY(list);
  QVERIFY(pin);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  auto *notes = list->property("model").value<NoteListModel *>();
  QVERIFY(notes);
  notes->toggleSelected(0);
  QTRY_VERIFY(pin->isVisible());
  QCOMPARE(pin->property("text").toString(), u"Pin"_s);

  click(window, pin);

  QTRY_COMPARE(pin->property("text").toString(), u"Unpin"_s);
}

void tst_App::dialogKeepsItsFieldsWhenTheWindowGetsNarrow() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  auto *dialog = window->findChild<QQuickItem *>(u"newNoteDialog"_s);
  auto *field = window->findChild<QQuickItem *>(u"newNoteTitle"_s);
  QVERIFY(dialog);
  QVERIFY(field);
  QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
  QTRY_VERIFY(dialog->property("opened").toBool());
  QTRY_VERIFY(field->isVisible());

  window->resize(390, 844);

  QTRY_COMPARE(window->contentItem()->width(), 390.0);
  QVERIFY(field->isVisible());
}

void tst_App::layoutMenuKeepsTheRowTextWhenTheLayoutChanges() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *button = window->findChild<QQuickItem *>(u"layoutButton"_s);
  auto *compact = window->findChild<QQuickItem *>(u"compactLayoutItem"_s);
  auto *title = window->findChild<QQuickItem *>(u"titleRowTextItem"_s);
  QVERIFY(button);
  QVERIFY(compact);
  QVERIFY(title);
  click(window, button);
  QTRY_VERIFY(compact->isVisible());
  QVERIFY(title->property("checked").toBool());

  click(window, compact);

  QTRY_COMPARE(app.configuration().listLayout(),
               AppConfiguration::ListLayout::Compact);
  QVERIFY(title->property("checked").toBool());
}

void tst_App::returnDuringASelectionTogglesTheRow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n", thursdayMorning()));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 2);
  auto *notes = list->property("model").value<NoteListModel *>();
  QVERIFY(notes);
  notes->toggleSelected(0);
  QVERIFY(list->setProperty("currentIndex", 1));
  list->forceActiveFocus();

  QTest::keyClick(window, Qt::Key_Return);

  QTRY_COMPARE(notes->selectionCount(), 2);
  QCOMPARE(app.workspace().documentPath(), QString());
}

void tst_App::bookmarkInTheDrawerShowsItsNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Folder/marked.md"_s,
                   "---\nbookmark: true\n---\n# Marked\n"));
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  auto *drawer = window->findChild<QObject *>(u"sidebarDrawer"_s);
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  QVERIFY(shell);
  QVERIFY(drawer);
  QVERIFY(sidebar);
  QVERIFY(pages);
  QVERIFY(QMetaObject::invokeMethod(sidebar, "binRequested"));
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QVERIFY(shell->setProperty("sidebarOpen", true));
  QTRY_VERIFY(drawer->property("opened").toBool());
  QTRY_COMPARE(itemsNamed(sidebar, u"bookmarkRow"_s).size(), 1);

  click(window, itemsNamed(sidebar, u"bookmarkRow"_s).constFirst());

  QTRY_COMPARE(app.workspace().documentPath(), u"Folder/marked.md"_s);
  QTRY_VERIFY(!drawer->property("visible").toBool());
  QTRY_COMPARE(pages->property("depth").toInt(), 1);
}

void tst_App::listShortcutsSleepUnderAPage() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  auto *refresh = window->findChild<QObject *>(u"refreshShortcut"_s);
  auto *newNote = window->findChild<QObject *>(u"newNoteShortcut"_s);
  QVERIFY(sidebar);
  QVERIFY(pages);
  QVERIFY(refresh);
  QVERIFY(newNote);
  const auto activation = [](const QObject *shortcut) {
    const QMetaObject *type = shortcut->metaObject();
    return type->method(type->indexOfSignal("activated()"));
  };
  QSignalSpy refreshes(refresh, activation(refresh));
  QSignalSpy newNotes(newNote, activation(newNote));
  QVERIFY(QMetaObject::invokeMethod(sidebar, "settingsRequested"));
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());

  QTest::keySequence(window, QKeySequence::Refresh);
  QTest::keySequence(window, QKeySequence::New);

  QCOMPARE(refreshes.count(), 0);
  QCOMPARE(newNotes.count(), 0);
}

void tst_App::binLineKeepsAPercentOfTheFolder() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Draft %2/a.md"_s, "# A\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(list);
  QVERIFY(sidebar);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  auto *notes = list->property("model").value<NoteListModel *>();
  QVERIFY(notes);
  app.workspace().setFolder(u"Draft %2"_s);
  QTRY_COMPARE(notes->pathAt(0), u"Draft %2/a.md"_s);
  notes->moveToBin({u"Draft %2/a.md"_s});
  QTRY_COMPARE(list->property("count").toInt(), 0);

  QVERIFY(QMetaObject::invokeMethod(sidebar, "binRequested"));

  QTRY_VERIFY(window->findChild<QQuickItem *>(u"recycleBinPage"_s));
  auto *page = window->findChild<QQuickItem *>(u"recycleBinPage"_s);
  QTRY_COMPARE(itemsNamed(page, u"binItemDetail"_s).size(), 1);
  QVERIFY(itemsNamed(page, u"binItemDetail"_s)
              .constFirst()
              ->property("text")
              .toString()
              .startsWith(u"In Draft %2, "_s));
}

void tst_App::attributeGroupShowsMarkupAsText() {
  const QString key = u"<i>k</i>"_s;
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"n.md"_s, "---\n<i>k</i>: v\n---\n# N\n"));
  App app(data);
  app.configuration().setAttributeKeys({key});

  QQuickWindow *window = app.load({1280, 800});

  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(sidebar);
  QTRY_VERIFY(itemWithText(itemsNamed(sidebar, u"attributeGroup"_s), key));
  QVERIFY(
      showsAsText(itemWithText(itemsNamed(sidebar, u"attributeGroup"_s), key)));
}

void tst_App::startChoiceShowsMarkupAsText() {
  const QString title = u"<b>Start</b>"_s;
  const AppData data;
  QVERIFY(data.isValid());
  QVERIFY(data.addRepository(title));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  QVERIFY(sidebar);

  QVERIFY(QMetaObject::invokeMethod(sidebar, "settingsRequested"));

  QTRY_VERIFY(
      itemWithText(itemsNamed(window->contentItem(), u"startChoice"_s), title));
  const QQuickItem *choice =
      itemWithText(itemsNamed(window->contentItem(), u"startChoice"_s), title);
  QVERIFY(showsAsText(choice->property("contentItem").value<QQuickItem *>()));
}

void tst_App::pickerShowsMarkupOfARepositoryAsText() {
  const QString title = u"<b>Start</b>"_s;
  const AppData data;
  QVERIFY(data.isValid());
  QVERIFY(data.addRepository(u"Notes"_s));
  QVERIFY(data.addRepository(title));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  auto *picker = window->findChild<QQuickItem *>(u"destinationPicker"_s);
  auto *repositoryBox =
      window->findChild<QQuickItem *>(u"destinationRepository"_s);
  QVERIFY(picker);
  QVERIFY(repositoryBox);
  QVERIFY(QMetaObject::invokeMethod(picker, "open"));
  QTRY_VERIFY(picker->property("opened").toBool());
  auto *popup = repositoryBox->property("popup").value<QObject *>();
  QVERIFY(popup);

  QVERIFY(QMetaObject::invokeMethod(popup, "open"));

  QTRY_VERIFY(popup->property("opened").toBool());
  auto *choices = popup->property("contentItem").value<QQuickItem *>();
  QVERIFY(choices);
  QTRY_VERIFY(rowAt(choices, 1));
  const QQuickItem *choice = rowAt(choices, 1);
  QCOMPARE(choice->property("text").toString(), title);
  QVERIFY(showsAsText(choice->property("contentItem").value<QQuickItem *>()));
}

void tst_App::longCodeLineDoesNotWidenThePage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"code.md"_s,
                   "```\n" + QByteArray(400, 'x') + "\n```\n\nAfter\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"code.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 2);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *code = row->findChild<QQuickItem *>(u"codeFlickable"_s);
  QVERIFY(code);

  QCOMPARE_GT(code->property("contentWidth").toReal(), code->width());
  QCOMPARE_LE(view->property("contentWidth").toReal(), view->width());
  const qreal right = sceneRect(view).right();
  const QList<QQuickItem *> items = unclippedTree(row);
  for (const QQuickItem *item : items) {
    QVERIFY2(sceneRect(item).right() <= right,
             qPrintable(u"%1 ends at %2"_s.arg(
                 QString::fromLatin1(item->metaObject()->className()),
                 QString::number(sceneRect(item).right()))));
  }
}

void tst_App::longNoteCreatesOnlyTheVisibleDelegates() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"long.md"_s, paragraphs("Paragraph", 5000)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));

  QQuickItem *view = viewOfNote(app, window, u"long.md"_s);

  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 5000);
  auto *content = view->property("contentItem").value<QQuickItem *>();
  QVERIFY(content);
  const QList<QQuickItem *> children = content->childItems();
  const auto rows =
      std::ranges::count(children, u"markdownRow"_s, &QObject::objectName);
  QCOMPARE_GT(rows, 0);
  QCOMPARE_LT(rows, 200);
}

void tst_App::negativeImageWidthShowsTheNaturalWidth() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"image.md"_s,
                   "<img src=\"dot.png\" width=\"-40\">\n"));
  QImage dot(30, 20, QImage::Format_ARGB32);
  dot.fill(Qt::red);
  QVERIFY(dot.save(data.filePath(*repository, u"dot.png"_s)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));

  QQuickItem *view = viewOfNote(app, window, u"image.md"_s);

  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *image = row->findChild<QQuickItem *>(u"noteImage"_s);
  QVERIFY(image);
  QTRY_VERIFY(image->isVisible());
  QCOMPARE(image->width(), 30.0);
}

void tst_App::openedNoteStartsAtItsTop() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, paragraphs("Alpha", 300)));
  QVERIFY(data.put(*repository, u"b.md"_s, paragraphs("Beta", 300)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"a.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 300);
  QVERIFY(view->setProperty("contentY", 4000.0));
  QTRY_COMPARE_GT(topRow(view), 50);

  app.workspace().setDocumentPath(u"b.md"_s);

  QTRY_COMPARE(app.workspace().documentPath(), u"b.md"_s);
  QTRY_COMPARE(topRow(view), 0);
}

void tst_App::linkWithAHeadingScrollsToIt() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"b.md"_s,
                   "# B\n\n" + paragraphs("Filler", 200) + "## Target\n\n" +
                       paragraphs("After", 100)));
  QVERIFY(data.put(*repository, u"a.md"_s, "[[b#Target|Go there]]\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"a.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *text = row->findChild<QQuickItem *>(u"rowText"_s);
  QVERIFY(text);

  QVERIFY(clickLink(window, text));

  QTRY_COMPARE(app.workspace().documentPath(), u"b.md"_s);
  QTRY_COMPARE(topRow(view), 201);
}

void tst_App::missingNoteLinkOffersToCreate() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Journal/today.md"_s, "[[Ideas]]\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"Journal/today.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *text = row->findChild<QQuickItem *>(u"rowText"_s);
  QVERIFY(text);

  QVERIFY(clickLink(window, text));

  auto *dialog = window->findChild<QQuickItem *>(u"createNoteDialog"_s);
  QVERIFY(dialog);
  QTRY_VERIFY(dialog->property("opened").toBool());
  QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
  QTRY_COMPARE(app.workspace().documentPath(), u"Journal/Ideas.md"_s);
  QVERIFY(QFile::exists(data.filePath(*repository, u"Journal/Ideas.md"_s)));
}

void tst_App::linkToATableOpensIt() {
#ifndef QTZETTEL_FORMAT_CSV
  QSKIP("The build has no format for CSV files");
#endif
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"today.md"_s, "[[data.csv]]\n"));
  QVERIFY(data.put(*repository, u"data.csv"_s, "a,b\n1,2\n"));
  UrlCatcher catcher;
  QDesktopServices::setUrlHandler(u"file"_s, &catcher, "open");
  const auto unset =
      qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"file"_s); });
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"today.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *text = row->findChild<QQuickItem *>(u"rowText"_s);
  QVERIFY(text);

  QVERIFY(clickLink(window, text));

  QTRY_COMPARE(app.workspace().documentPath(), u"data.csv"_s);
  QTRY_VERIFY(window->findChild<QQuickItem *>(u"csvGrid"_s) != nullptr &&
              window->findChild<QQuickItem *>(u"csvGrid"_s)->isVisible());
  QVERIFY(catcher.urls().isEmpty());
}

void tst_App::imageTapAsksTheSystemToOpenIt() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"image.md"_s, "![dot](dot.png)\n"));
  QImage dot(30, 20, QImage::Format_ARGB32);
  dot.fill(Qt::red);
  QVERIFY(dot.save(data.filePath(*repository, u"dot.png"_s)));
  UrlCatcher catcher;
  QDesktopServices::setUrlHandler(u"file"_s, &catcher, "open");
  const auto unset =
      qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"file"_s); });
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"image.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *image = row->findChild<QQuickItem *>(u"noteImage"_s);
  QVERIFY(image);
  QTRY_VERIFY(image->isVisible());

  click(window, image);

  QTRY_COMPARE(catcher.urls().size(), 1);
  QCOMPARE(catcher.urls().constFirst(), app.workspace().fileUrl(u"dot.png"_s));
}

void tst_App::secondTapOnAHeadingScrollsAgain() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"long.md"_s,
                   "# Top\n\n" + paragraphs("Filler", 200) + "## Middle\n\n" +
                       paragraphs("After", 100)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"long.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 302);
  auto *outline = window->findChild<QQuickItem *>(u"outlineList"_s);
  QVERIFY(outline);
  QTRY_COMPARE(outline->property("count").toInt(), 2);
  QQuickItem *middle = rowAt(outline, 1);
  QVERIFY(middle);
  click(window, middle);
  QTRY_COMPARE(topRow(view), 201);
  QVERIFY(QMetaObject::invokeMethod(view, "positionViewAtBeginning"));
  QTRY_COMPARE(topRow(view), 0);

  click(window, middle);

  QTRY_COMPARE(topRow(view), 201);
}

void tst_App::conflictMessageShowsAfterTheViewIsGone() {
#ifdef QTZETTEL_FAKE_FORMAT
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "first\n"));
  QVERIFY(data.put(*repository, u"a.fake"_s, "fake"));
  App app(data, noGitHub(), addFakeFormats);
  QVERIFY2(app.formatError().isEmpty(), qPrintable(app.formatError()));
  app.configuration().setAutoSave(false);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *text = editorOfNote(app, window, u"note.md"_s);
  QVERIFY(text);
  QTRY_COMPARE(text->property("text").toString(), u"first\n"_s);
  const QPointer<QQuickItem> noteView =
      window->findChild<QQuickItem *>(u"noteView"_s);
  QVERIFY(noteView);
  auto *notice = window->findChild<QObject *>(u"notice"_s);
  QVERIFY(notice);
  const auto pause = std::make_shared<QSemaphore>();
  const auto hold = std::make_shared<QSemaphore>();
  const auto resume = qScopeGuard([pause, hold] {
    pause->release();
    hold->release();
  });
  app.workspace().runOnWorker([pause] { pause->acquire(); });
  app.workspace().setDocumentPath(u"a.fake"_s);
  // Between aboutToChangeDocument and documentChanged: the saver sends these
  // keys at documentChanged.
  for (const char key : {'M', 'i', 'n', 'e', ' '}) {
    QTest::keyClick(window, key);
  }
  QTRY_COMPARE(text->property("text").toString(), u"Mine first\n"_s);
  app.workspace().runOnWorker([hold] { hold->acquire(); });
  pause->release();
  QTRY_COMPARE(app.workspace().documentPath(), u"a.fake"_s);
  QTRY_VERIFY(noteView.isNull());
  QVERIFY(data.put(*repository, u"note.md"_s, "theirs\n",
                   thursdayMorning().addDays(1)));

  hold->release();

  QTRY_VERIFY(notice->property("opened").toBool());
  QVERIFY(notice->property("text").toString().contains(u"note"_s));
#else
  QSKIP("The option QTZETTEL_FORMAT_FAKE is off");
#endif
}

void tst_App::outlineTapScrollsToTheHeading() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"long.md"_s,
                   "# Top\n\n" + paragraphs("Filler", 200) + "## Middle\n\n" +
                       paragraphs("After", 100)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"long.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 302);
  auto *outline = window->findChild<QQuickItem *>(u"outlineList"_s);
  QVERIFY(outline);
  QTRY_COMPARE(outline->property("count").toInt(), 2);
  QQuickItem *middle = rowAt(outline, 1);
  QVERIFY(middle);

  click(window, middle);

  QTRY_COMPARE(topRow(view), 201);
}

void tst_App::panelKeepsItsTabAcrossWidthClasses() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *tabs = window->findChild<QQuickItem *>(u"rightPanelTabs"_s);
  auto *tagsTab = window->findChild<QQuickItem *>(u"tagsTab"_s);
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  auto *drawer = window->findChild<QObject *>(u"rightDrawer"_s);
  QVERIFY(tabs);
  QVERIFY(tagsTab);
  QVERIFY(shell);
  QVERIFY(drawer);
  click(window, tagsTab);
  QTRY_COMPARE(tabs->property("currentIndex").toInt(), 2);

  window->resize(800, 800);
  QVERIFY(shell->setProperty("rightPanelOpen", true));

  QTRY_VERIFY(drawer->property("opened").toBool());
  QCOMPARE(tabs->property("currentIndex").toInt(), 2);
}

void tst_App::informationShowsTheCountsOfTheNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s,
                   "---\nid: 20260305\n---\n# A\n\none two three\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\nfour five\n"));
  QVERIFY(data.put(*repository, u"c.md"_s, "[[a]]\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(viewOfNote(app, window, u"a.md"_s));
  auto *button = window->findChild<QQuickItem *>(u"infoButton"_s);
  auto *dialog = window->findChild<QQuickItem *>(u"noteInfoDialog"_s);
  QVERIFY(button);
  QVERIFY(dialog);
  const auto shown = [window](const QString &name) {
    const auto *label = window->findChild<QQuickItem *>(name);
    return label ? label->property("text").toString() : QString();
  };
  click(window, button);
  QTRY_VERIFY(dialog->property("opened").toBool());
  QCOMPARE(shown(u"infoWords"_s), u"4"_s);
  QCOMPARE(shown(u"infoCharacters"_s), u"15"_s);
  QCOMPARE(shown(u"infoNoteId"_s), u"20260305"_s);
  QTRY_COMPARE(shown(u"infoBacklinks"_s), u"1"_s);
  QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
  QTRY_VERIFY(!dialog->property("opened").toBool());

  app.workspace().setDocumentPath(u"b.md"_s);
  QTRY_COMPARE(app.workspace().documentPath(), u"b.md"_s);
  click(window, button);

  QTRY_VERIFY(dialog->property("opened").toBool());
  QCOMPARE(shown(u"infoWords"_s), u"3"_s);
  QCOMPARE(shown(u"infoCharacters"_s), u"11"_s);
  QTRY_COMPARE(shown(u"infoBacklinks"_s), u"0"_s);
}

void tst_App::renameKeepsThePlaceInTheNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, paragraphs("Alpha", 300)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"a.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 300);
  QVERIFY(view->setProperty("contentY", 4000.0));
  QTRY_COMPARE_GT(topRow(view), 50);
  const int top = topRow(view);
  QSignalSpy shown(app.session(), &NoteSession::noteChanged);

  app.workspace().rename({.path = u"a.md"_s, .newName = u"b"_s});

  // The read at the new path, then the read after the reload of its row.
  QTRY_COMPARE(shown.count(), 2);
  QCOMPARE(app.workspace().documentPath(), u"b.md"_s);
  QCOMPARE(topRow(view), top);
}

void tst_App::taskTapKeepsThePlaceInATallRow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s,
                   QByteArray("word ").repeated(600) + "\n\n- [ ] t\n\n" +
                       paragraphs("After", 50)));
  App app(data);
  // No right panel, and room for the task under the first paragraph.
  QQuickWindow *window = app.load({1100, 1400});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"a.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 52);
  QVERIFY(view->setProperty("contentY", 100.0));
  // A row of the buffer that the view still makes holds a visible task box at
  // its top (Qt 6.12).
  QQuickItem *row = nullptr;
  QVERIFY(QMetaObject::invokeMethod(
      view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 1)));
  QVERIFY(row);
  QQuickItem *task = itemsNamed(row, u"taskBox"_s).value(0);
  QVERIFY(task);
  QVERIFY(sceneRect(view).contains(sceneRect(task)));
  QSignalSpy shown(app.session(), &NoteSession::noteChanged);

  click(window, task);

  QTRY_COMPARE(shown.count(), 1);
  QVERIFY(contentOf(data.filePath(*repository, u"a.md"_s)).contains("- [x] t"));
  QCOMPARE(view->property("contentY").toReal(), 100.0);
}

void tst_App::taskOfAnImageShowsItsCheckbox() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "- [ ] ![a](x.png)\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));

  QQuickItem *view = viewOfNote(app, window, u"a.md"_s);

  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QTRY_COMPARE(itemsNamed(view, u"taskBox"_s).size(), 1);
}

void tst_App::folderLinkToTheShownFolderShowsTheList() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Projects/plan.md"_s, "# Plan\n"));
  QVERIFY(data.put(*repository, u"note.md"_s, "[[Projects/]]\n"));
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setFolder(u"Projects"_s);
  QQuickItem *view = viewOfNote(app, window, u"note.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *text = row->findChild<QQuickItem *>(u"rowText"_s);
  QVERIFY(text);

  QVERIFY(clickLink(window, text));

  QTRY_COMPARE(app.workspace().documentPath(), QString());
}

void tst_App::resizeKeepsTheImageShown() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(
      data.put(*repository, u"image.md"_s, "![A wide picture](wide.png)\n"));
  QImage wide(800, 200, QImage::Format_ARGB32);
  wide.fill(Qt::red);
  QVERIFY(wide.save(data.filePath(*repository, u"wide.png"_s)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"image.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *image = row->findChild<QQuickItem *>(u"noteImage"_s);
  QVERIFY(image);
  QTRY_VERIFY(image->isVisible());
  QSignalSpy hidden(image, &QQuickItem::visibleChanged);
  const qreal width = view->width();

  window->resize(1600, 800);

  QTRY_VERIFY(view->width() > width);
  QCOMPARE(hidden.count(), 0);
}

void tst_App::findShortcutSleepsUnderAPage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "alpha\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(viewOfNote(app, window, u"a.md"_s));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  QVERIFY(sidebar);
  QVERIFY(pages);
  QVERIFY(QMetaObject::invokeMethod(sidebar, "settingsRequested"));
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());
  const QQuickItem *focus = window->activeFocusItem();

  QTest::keySequence(window, QKeySequence::Find);

  QCOMPARE(window->activeFocusItem(), focus);
}

void tst_App::backlinkInTheDrawerClosesTheDrawer() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "[[a]]\n"));
  App app(data);
  QQuickWindow *window = app.load({1000, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(viewOfNote(app, window, u"a.md"_s));
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  auto *drawer = window->findChild<QObject *>(u"rightDrawer"_s);
  auto *tab = window->findChild<QQuickItem *>(u"backlinksTab"_s);
  auto *list = window->findChild<QQuickItem *>(u"backlinksList"_s);
  QVERIFY(shell);
  QVERIFY(drawer);
  QVERIFY(tab);
  QVERIFY(list);
  QVERIFY(shell->setProperty("rightPanelOpen", true));
  QTRY_VERIFY(drawer->property("opened").toBool());
  click(window, tab);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  QTRY_VERIFY(rowAt(list, 0) && rowAt(list, 0)->isVisible());

  click(window, rowAt(list, 0));

  QTRY_COMPARE(app.workspace().documentPath(), u"b.md"_s);
  QTRY_VERIFY(!drawer->property("opened").toBool());
}

void tst_App::longPressOnALinkOnlyShowsItsMenu_data() {
  QTest::addColumn<QByteArray>("note");
  QTest::newRow("text") << "[[b]]\n"_ba;
  QTest::newRow("table") << "| Link |\n|---|\n| [[b]] |\n"_ba;
}

void tst_App::longPressOnALinkOnlyShowsItsMenu() {
  QFETCH(QByteArray, note);
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, note));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"a.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *menu = window->findChild<QObject *>(u"linkMenu"_s);
  QVERIFY(menu);
  std::optional<QPoint> link;
  const QList<QQuickItem *> items = visibleTree(row);
  for (QQuickItem *item : items) {
    const QMetaObject *type = item->metaObject();
    for (int method = 0; method < type->methodCount() && !link; ++method) {
      if (type->method(method).name() == "linkAt") {
        link = linkPoint(item);
      }
    }
  }
  QVERIFY(link);

  QTest::mousePress(window, Qt::LeftButton, {}, *link);
  QTest::qWait(QGuiApplication::styleHints()->mousePressAndHoldInterval() +
               200);
  QTest::mouseRelease(window, Qt::LeftButton, {}, *link);

  QTRY_VERIFY(menu->property("opened").toBool());
  // The worker answers an open of the link before the refresh.
  QSignalSpy refreshed(&app.workspace(), &Workspace::documentsChanged);
  app.workspace().refresh();
  QVERIFY(refreshed.wait());
  QCOMPARE(app.workspace().documentPath(), u"a.md"_s);
}

void tst_App::touchTapOpensNoMenu_data() {
  QTest::addColumn<QString>("target");
  // The menu that a right-click on the target opens, or none.
  QTest::addColumn<QString>("menu");
  QTest::newRow("note row") << u"note row"_s << u"rowMenu"_s;
  QTest::newRow("add button") << u"addButton"_s << u"addMenu"_s;
  QTest::newRow("link") << u"link"_s << u"linkMenu"_s;
  QTest::newRow("new repository button")
      << u"newRepositoryButton"_s << QString();
}

void tst_App::touchTapOpensNoMenu() {
  QFETCH(QString, target);
  QFETCH(QString, menu);
  static QPointingDevice *const touchScreen = QTest::createTouchDevice();
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "[[b]]\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  std::optional<QPoint> point;
  if (target == u"link") {
    QQuickItem *view = viewOfNote(app, window, u"a.md"_s);
    QVERIFY(view);
    QTRY_COMPARE(view->property("count").toInt(), 1);
    QQuickItem *row = rowAt(view, 0);
    QVERIFY(row);
    point = linkPoint(row->findChild<QQuickItem *>(u"rowText"_s));
  } else if (target == u"note row") {
    auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
    QVERIFY(list);
    QTRY_VERIFY(rowAt(list, 0) && rowAt(list, 0)->isVisible());
    point = sceneRect(rowAt(list, 0)).center().toPoint();
  } else {
    if (target == u"newRepositoryButton") {
      auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
      auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
      QVERIFY(sidebar);
      QVERIFY(pages);
      QVERIFY(QMetaObject::invokeMethod(sidebar, "repositoriesRequested"));
      QTRY_COMPARE(pages->property("depth").toInt(), 2);
      QTRY_VERIFY(!pages->property("busy").toBool());
    }
    auto *item = window->findChild<QQuickItem *>(target);
    QVERIFY(item);
    point = sceneRect(item).center().toPoint();
  }
  QVERIFY(point);
  const qsizetype repositories = app.workspace().repositories().size();

  QTest::touchEvent(window, touchScreen).press(0, *point, window);
  QTest::touchEvent(window, touchScreen).release(0, *point, window);

  // The worker answers a new repository before the refresh.
  QSignalSpy refreshed(&app.workspace(), &Workspace::documentsChanged);
  app.workspace().refresh();
  QVERIFY(refreshed.wait());
  QCOMPARE(app.workspace().repositories().size(), repositories);
  if (!menu.isEmpty()) {
    auto *popup = window->findChild<QObject *>(menu);
    QVERIFY(popup);
    QVERIFY(!popup->property("visible").toBool());
  }
}

void tst_App::textTypedBeforeACloseIsSaved() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  {
    App app(data);
    app.configuration().setAutoSavePause(60'000);
    QQuickWindow *window = app.load({1280, 800});
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QVERIFY(viewOfNote(app, window, u"note.md"_s));
    auto *button = window->findChild<QQuickItem *>(u"editButton"_s);
    auto *text = window->findChild<QQuickItem *>(u"editorText"_s);
    QVERIFY(button);
    QVERIFY(text);
    click(window, button);
    QTRY_VERIFY(text->hasActiveFocus());
    QTRY_COMPARE(text->property("text").toString(), u"# Note\n"_s);
    for (const char key : {'T', 'y', 'p', 'e', 'd', ' '}) {
      QTest::keyClick(window, key);
    }
    QTRY_COMPARE(text->property("text").toString(), u"Typed # Note\n"_s);

    window->close();
  }

  QCOMPARE(contentOf(data.filePath(*repository, u"note.md"_s)),
           "Typed # Note\n"_ba);
}

void tst_App::coloringOffRemovesAllFormats() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Heading\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(viewOfNote(app, window, u"note.md"_s));
  auto *button = window->findChild<QQuickItem *>(u"editButton"_s);
  auto *text = window->findChild<QQuickItem *>(u"editorText"_s);
  QVERIFY(button);
  QVERIFY(text);
  click(window, button);
  QTRY_COMPARE(text->property("text").toString(), u"# Heading\n"_s);
  const auto *document =
      text->property("textDocument").value<QQuickTextDocument *>();
  QVERIFY(document);
  const auto formatted = [document] {
    return !document->textDocument()
                ->firstBlock()
                .layout()
                ->formats()
                .isEmpty();
  };
  QTRY_VERIFY(formatted());

  app.configuration().setColoring(false);

  QTRY_VERIFY(!formatted());
}

void tst_App::eachActionIsOneUndoStep() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Text\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *text = editorOfNote(app, window, u"note.md"_s);
  QVERIFY(text);
  QTRY_COMPARE(text->property("text").toString(), u"Text\n"_s);
  QVERIFY(text->setProperty("cursorPosition", 4));
  QTest::keySequence(window,
                     EditorActions::shortcutOf(EditorActions::Action::Table));
  QTRY_VERIFY(text->property("text").toString().contains(u"| --- |"_s));

  QVERIFY(QMetaObject::invokeMethod(text, "undo"));

  QCOMPARE(text->property("text").toString(), u"Text\n"_s);
}

void tst_App::groupOpensItsMembers() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Title\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *text = editorOfNote(app, window, u"note.md"_s);
  QVERIFY(text);
  QTRY_COMPARE(text->property("text").toString(), u"Title\n"_s);
  auto *toolbar = window->findChild<QQuickItem *>(u"editorToolbar"_s);
  QVERIFY(toolbar);
  QQuickItem *group =
      buttonOf(toolbar, u"toolbarButton"_s, EditorActions::Action::Headings);
  QVERIFY(group);
  QTRY_COMPARE(sceneRect(toolbar).bottom(), 800.0);
  click(window, group);
  auto *grid = window->findChild<QObject *>(u"actionGrid"_s);
  QVERIFY(grid);
  QTRY_VERIFY(grid->property("opened").toBool());
  QQuickItem *member = buttonOf(window->contentItem(), u"groupMember"_s,
                                EditorActions::Action::Heading2);
  QVERIFY(member);
  // The grid shows the members of the group.
  QTRY_COMPARE_GT(member->x(), 0.0);

  click(window, member);

  QTRY_COMPARE(text->property("text").toString(), u"## Title\n"_s);
}

void tst_App::noTwoActionsShareAKey() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Text\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(editorOfNote(app, window, u"note.md"_s));

  QStringList keys;
  QStringList shared;
  const QList<QObject *> objects = window->findChildren<QObject *>();
  for (const QObject *object : objects) {
    if (!object->inherits("QQuickShortcut") ||
        !object->property("enabled").toBool()) {
      continue;
    }
    const QList<QKeySequence> sequences = sequencesOf(object);
    for (const QKeySequence &sequence : sequences) {
      const QString key = sequence.toString(QKeySequence::PortableText);
      (keys.contains(key) ? shared : keys).append(key);
    }
  }

  QVERIFY2(shared.isEmpty(), qPrintable(shared.join(u", "_s)));
  QCOMPARE_GT(keys.size(), 30);
}

void tst_App::notePickerOffersToCreateAMissingNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Text\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *text = editorOfNote(app, window, u"note.md"_s);
  QVERIFY(text);
  QTRY_COMPARE(text->property("text").toString(), u"Text\n"_s);
  QVERIFY(text->setProperty("cursorPosition", 4));
  for (const char key : {'[', '[', 'L', 'i', 's', 'b', 'o', 'n'}) {
    QTest::keyClick(window, key);
  }
  auto *picker = window->findChild<QObject *>(u"picker"_s);
  auto *rows = window->findChild<QQuickItem *>(u"pickerRows"_s);
  QVERIFY(picker);
  QVERIFY(rows);
  QTRY_VERIFY(picker->property("opened").toBool());
  QTRY_COMPARE(rows->property("count").toInt(), 1);

  QTest::keyClick(window, Qt::Key_Return);

  QTRY_VERIFY(QFile::exists(data.filePath(*repository, u"Lisbon.md"_s)));
  QTRY_COMPARE(text->property("text").toString(), u"Text[[Lisbon]]\n"_s);
}

void tst_App::escapeLeavesTheTypedText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Text\n"));
  QVERIFY(data.put(*repository, u"plan.md"_s, "# Plan\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *text = editorOfNote(app, window, u"note.md"_s);
  QVERIFY(text);
  QTRY_COMPARE(text->property("text").toString(), u"Text\n"_s);
  QVERIFY(text->setProperty("cursorPosition", 4));
  for (const char key : {'[', '[', 'P', 'l', 'a'}) {
    QTest::keyClick(window, key);
  }
  auto *picker = window->findChild<QObject *>(u"picker"_s);
  QVERIFY(picker);
  QTRY_VERIFY(picker->property("opened").toBool());

  QTest::keyClick(window, Qt::Key_Escape);

  QTRY_VERIFY(!picker->property("opened").toBool());
  QCOMPARE(text->property("text").toString(), u"Text[[Pla\n"_s);
}

void tst_App::viewTakesTheSavedTextOnlyWhenItShows() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Text\n"));
  App app(data);
  app.configuration().setAutoSavePause(20);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *text = editorOfNote(app, window, u"note.md"_s);
  QVERIFY(text);
  QTRY_COMPARE(text->property("text").toString(), u"Text\n"_s);
  auto *view = window->findChild<QQuickItem *>(u"markdownView"_s);
  QVERIFY(view);
  auto *rows = view->property("model").value<NoteDocumentModel *>();
  QVERIFY(rows);
  QSignalSpy rebuilds(rows, &NoteDocumentModel::rowsRebuilt);

  QTest::keyClick(window, 'x');

  QTRY_COMPARE(contentOf(data.filePath(*repository, u"note.md"_s)),
               "xText\n"_ba);
  QTRY_COMPARE(app.session()->text(), u"xText\n"_s);
  QCOMPARE(rebuilds.count(), 0);

  click(window, window->findChild<QQuickItem *>(u"editButton"_s));

  QTRY_VERIFY(rows->index(0)
                  .data(NoteDocumentModel::TextRole)
                  .toString()
                  .contains(u"xText"_s));
}

void tst_App::typedTextAloneStartsNoSearch() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "alpha\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  SearchResultModel *results = searchResultsOf(window);
  QVERIFY(results);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());

  QVERIFY(typeSearch(window, "alpha"_L1));

  QCOMPARE(results->state(), SearchResultModel::State::Idle);
  QTest::keyClick(window, Qt::Key_Return);
  QTRY_COMPARE(results->count(), 1);
}

void tst_App::attributeValueFromTheSidebarStartsASearch() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "---\nstatus: draft\n---\n# A\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "---\nstatus: done\n---\n# B\n"));
  App app(data);
  app.configuration().setAttributeKeys({u"status"_s});
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  auto *list = window->findChild<QQuickItem *>(u"searchResults"_s);
  QVERIFY(sidebar);
  QVERIFY(list);
  QTRY_COMPARE(attributeRows(sidebar, u"status"_s),
               (QStringList{u"done -1"_s, u"draft -1"_s}));

  click(window,
        itemWithText(itemsNamed(sidebar, u"attributeRow"_s), u"draft"_s));

  QTRY_VERIFY(list->isVisible());
  QTRY_COMPARE(list->property("count").toInt(), 1);
  QCOMPARE(searchResultsOf(window)->pathAt(0), u"a.md"_s);
}

void tst_App::tagTapInANoteStartsASearch() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "See #idea here\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n#idea\n"));
  QVERIFY(data.put(*repository, u"c.md"_s, "# C\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"a.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *text = row->findChild<QQuickItem *>(u"rowText"_s);
  QVERIFY(text);

  QVERIFY(clickLink(window, text));

  auto *list = window->findChild<QQuickItem *>(u"searchResults"_s);
  QVERIFY(list);
  QTRY_VERIFY(list->isVisible());
  QTRY_COMPARE(list->property("count").toInt(), 2);
}

void tst_App::queryErrorShowsAMessage() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "alpha\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  auto *message = window->findChild<QQuickItem *>(u"searchError"_s);
  QVERIFY(message);

  QVERIFY(typeSearch(window, "-beta"_L1));
  QTest::keyClick(window, Qt::Key_Return);

  QTRY_VERIFY(message->isVisible());
  QVERIFY(!message->property("text").toString().isEmpty());
}

void tst_App::closeGivesTheFolderBack() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Sub/a.md"_s, "alpha\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "alpha\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  auto *close = window->findChild<QQuickItem *>(u"searchCloseButton"_s);
  QVERIFY(list);
  QVERIFY(close);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setFolder(u"Sub"_s);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  QVERIFY(typeSearch(window, "alpha"_L1));
  QTest::keyClick(window, Qt::Key_Return);
  SearchResultModel *results = searchResultsOf(window);
  QVERIFY(results);
  QTRY_COMPARE(results->count(), 2);
  QVERIFY(!list->isVisible());

  click(window, close);

  QTRY_VERIFY(list->isVisible());
  QCOMPARE(app.workspace().folder(), u"Sub"_s);
  QTRY_COMPARE(list->property("count").toInt(), 1);
}

void tst_App::searchAt390FitsTheWindow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  // More chips than lines of the window.
  constexpr int tagCount = 48;
  QStringList tags;
  tags.reserve(tagCount);
  for (int number = 1; number <= tagCount; ++number) {
    tags.append(u"a-long-tag-name-%1"_s.arg(number));
  }
  QVERIFY(data.put(*repository, u"a.md"_s,
                   (u"# A\n\n#"_s + tags.join(u" #"_s) + u'\n').toUtf8()));
  App app(data);
  QQuickWindow *window = app.load({390, 844});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *panel = window->findChild<QQuickItem *>(u"searchPanel"_s);
  auto *list = window->findChild<QQuickItem *>(u"searchResults"_s);
  QVERIFY(panel);
  QVERIFY(list);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());

  auto *search = window->findChild<QObject *>(u"search"_s);
  QVERIFY(search);
  for (const QString &tag : tags) {
    app.workspace().requestSearch({.attribute = u"tags"_s, .value = tag});
    QTRY_COMPARE(list->property("count").toInt(), 1);
  }

  QTRY_COMPARE(search->property("tags").toStringList(), tags);
  QTRY_VERIFY(list->isVisible());
  // The positioners lay out the chips before a frame.
  const QSignalSpy frames(window, &QQuickWindow::frameSwapped);
  window->update();
  QTRY_VERIFY(frames.count() >= 2);
  QQuickItem *row = rowAt(list, 0);
  QVERIFY(row);
  QList<QQuickItem *> items = unclippedTree(panel);
  items << row;
  for (const QQuickItem *item : std::as_const(items)) {
    const QRectF rect = sceneRect(item);
    QVERIFY2(rect.left() >= 0 && rect.right() <= 390 && rect.top() >= 0 &&
                 rect.bottom() <= 844,
             qPrintable(u"%1 at %2, %3, %4 x %5"_s.arg(item->objectName())
                            .arg(sceneRect(item).x())
                            .arg(sceneRect(item).y())
                            .arg(sceneRect(item).width())
                            .arg(sceneRect(item).height())));
  }
}

void tst_App::searchIndicatorStartsTheSearch() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "alpha\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  SearchResultModel *results = searchResultsOf(window);
  QVERIFY(results);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  QVERIFY(typeSearch(window, "alpha"_L1));
  QQuickItem *indicator = searchIndicator(window, "searchIndicator");
  QVERIFY(indicator);

  click(window, indicator);

  QTRY_COMPARE(results->count(), 1);
}

void tst_App::clearIndicatorClearsTheSearchedText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "alpha\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  SearchResultModel *results = searchResultsOf(window);
  QVERIFY(results);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  QVERIFY(typeSearch(window, "alpha"_L1));
  QQuickItem *indicator = searchIndicator(window, "clearIndicator");
  QVERIFY(indicator);
  QTRY_VERIFY(indicator->isVisible());

  click(window, indicator);
  QTest::keyClick(window, Qt::Key_Return);

  QTRY_VERIFY(results->state() != SearchResultModel::State::Running);
  QCOMPARE(results->count(), 0);
}

namespace {

// The reset dialog of `window` that is open, or null.
QQuickItem *openResetDialog(const QQuickWindow *window) {
  const QList<QQuickItem *> dialogs =
      window->findChildren<QQuickItem *>(u"resetDialog"_s);
  const auto open = std::ranges::find_if(dialogs, [](const QQuickItem *item) {
    return item->property("opened").toBool();
  });
  return open == dialogs.end() ? nullptr : *open;
}

// The key manager page, opened from the settings page.
QQuickItem *openKeyManager(QQuickWindow *window) {
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  if (sidebar == nullptr ||
      !QMetaObject::invokeMethod(sidebar, "settingsRequested") ||
      !QTest::qWaitFor([window] {
        return window->findChild<QQuickItem *>(u"configurationPage"_s) !=
               nullptr;
      })) {
    return nullptr;
  }
  auto *settings = window->findChild<QQuickItem *>(u"configurationPage"_s);
  if (!QMetaObject::invokeMethod(settings, "keysRequested") ||
      !QTest::qWaitFor([window] {
        return window->findChild<QQuickItem *>(u"keyManagerPage"_s) != nullptr;
      })) {
    return nullptr;
  }
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  if (pages == nullptr ||
      !QTest::qWaitFor([pages] { return !pages->property("busy").toBool(); })) {
    return nullptr;
  }
  return window->findChild<QQuickItem *>(u"keyManagerPage"_s);
}

// A repository of `data` with the note a.md, synced with a bare remote at
// `remote` with `sync` as its settings.
std::expected<Repository, QString> syncedRepository(const AppData &data,
                                                    const QString &remote,
                                                    SyncSettings sync) {
  if (!makeBareRemote(remote)) {
    return std::unexpected(u"No bare remote"_s);
  }
  auto repository = data.addRepository(u"Notes"_s);
  if (!repository || !data.put(*repository, u"a.md"_s, "# A\n")) {
    return std::unexpected(u"No repository"_s);
  }
  sync.remoteUrl = remote;
  sync.branch = u"main"_s;
  auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  if (!registry) {
    return std::unexpected(registry.error());
  }
  if (const auto set = registry->setSync(repository->id, sync); !set) {
    return std::unexpected(set.error());
  }
  auto git = GitRepository::init(data.filePath(*repository, {}),
                                 {.url = remote, .branch = u"main"_s});
  if (!git) {
    return std::unexpected(git.error());
  }
  const auto synced = git->sync({.branch = {},
                                 .message = u"Sync"_s,
                                 .committer = {},
                                 .now = thursdayMorning()},
                                {});
  if (!synced) {
    return std::unexpected(synced.error().message);
  }
  repository->sync = sync;
  return *std::move(repository);
}

// Signs `app` in to the account of `server`.
bool signIn(App &app, GitHubServer &server) {
  server.on("GET", "/user",
            {.status = 200,
             .headers = {},
             .body = R"({"login":"octocat","name":"The Octocat",)"
                     R"("email":"octocat@example.com"})"});
  app.github().signIn(u"ghp_t0kenOfTheTest"_s);
  return QTest::qWaitFor([&app] { return app.github().isSignedIn(); });
}

// Makes `server` list the repositories with these full names and clone URLs.
void listRepositories(GitHubServer &server,
                      const QList<std::pair<QString, QString>> &repositories) {
  QJsonArray page;
  for (const auto &[fullName, cloneUrl] : repositories) {
    page.append(QJsonObject{{u"full_name"_s, fullName},
                            {u"private"_s, true},
                            {u"clone_url"_s, cloneUrl},
                            {u"default_branch"_s, u"main"_s}});
  }
  server.on("GET", "/user/repos?per_page=100",
            {.status = 200,
             .headers = {},
             .body = QJsonDocument(page).toJson(QJsonDocument::Compact)});
}

// Makes `server` answer a create with a repository at `cloneUrl`.
void answerCreate(GitHubServer &server, const QString &cloneUrl) {
  server.on(
      "POST", "/user/repos",
      {.status = 201,
       .headers = {},
       .body = QJsonDocument(QJsonObject{{u"full_name"_s, u"octocat/notes"_s},
                                         {u"private"_s, true},
                                         {u"clone_url"_s, cloneUrl},
                                         {u"default_branch"_s, u"main"_s}})
                   .toJson(QJsonDocument::Compact)});
}

qsizetype repositoryFolders(const AppData &data) {
  return QDir(data.path() + u"/repositories"_s)
      .entryList(QDir::Dirs | QDir::NoDotAndDotDot)
      .size();
}

// Opens the picker of GitHub repositories of `window`.
QQuickItem *openPicker(QQuickWindow *window) {
  auto *picker = window->findChild<QQuickItem *>(u"gitHubPicker"_s);
  if (picker == nullptr || !QMetaObject::invokeMethod(picker, "open") ||
      !QTest::qWaitFor(
          [picker] { return picker->property("opened").toBool(); })) {
    return nullptr;
  }
  return picker;
}

} // namespace

void tst_App::networkErrorEndsTheRunningState() {
  const AppData data;
  QVERIFY(data.isValid());
  const QString remote = QDir(data.path()).filePath(u"remote"_s);
  const auto repository = syncedRepository(data, remote, {});
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(QDir(remote).removeRecursively());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *button = window->findChild<QQuickItem *>(u"syncButton"_s);
  QVERIFY(button);
  QTRY_VERIFY(button->isEnabled());

  click(window, button);

  QTRY_COMPARE(app.sync().state(), SyncController::State::Failed);
  QVERIFY(button->isEnabled());
}

void tst_App::failedCloneLeavesNoRepository() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  App app(data);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  QSignalSpy failed(&app.sync(), &SyncController::cloneFailed);

  app.sync().clone(u"Cloned"_s,
                   {{u"url"_s, QDir(data.path()).filePath(u"nowhere"_s)},
                    {u"password"_s, u"token"_s}});

  QVERIFY(failed.wait());
  QCOMPARE(app.secrets().keys(), QStringList());
  QTRY_COMPARE(app.workspace().repositories().size(), 1);
  QCOMPARE(QDir(data.path() + u"/repositories"_s)
               .entryList(QDir::Dirs | QDir::NoDotAndDotDot)
               .size(),
           1);
}

void tst_App::refusedCloneUrlOpensNoProgress() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *dialog = window->findChild<QQuickItem *>(u"cloneDialog"_s);
  auto *progress = window->findChild<QQuickItem *>(u"cloneProgress"_s);
  auto *url = window->findChild<QQuickItem *>(u"remoteUrlField"_s);
  QVERIFY(dialog);
  QVERIFY(progress);
  QVERIFY(url);
  QVERIFY(dialog->setProperty("repositoryTitle", u"Cloned"_s));
  QVERIFY(url->setProperty("text", u"https://me:tok@host/x.git"_s));
  QSignalSpy failed(&app.sync(), &SyncController::cloneFailed);

  QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));

  QCOMPARE(failed.size(), 1);
  QVERIFY(!QTest::qWaitFor(
      [progress] { return progress->property("opened").toBool(); }, 1000));
}

void tst_App::syncButtonIsDisabledWithNoRemote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  QVERIFY(data.put(*notes, u"a.md"_s, "# A\n"));
  const QString remote = QDir(data.path()).filePath(u"remote"_s);
  QVERIFY(makeBareRemote(remote));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  auto *button = window->findChild<QQuickItem *>(u"syncButton"_s);
  QVERIFY(button);
  QVERIFY(!button->isEnabled());
  QSignalSpy connected(&app.sync(), &SyncController::connected);

  app.sync().connectRemote({{u"url"_s, remote}, {u"branch"_s, u"main"_s}});

  QVERIFY(connected.wait());
  QTRY_VERIFY(button->isEnabled());
}

void tst_App::connectClearsTheToken() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const QString remote = QDir(data.path()).filePath(u"remote"_s);
  QVERIFY(makeBareRemote(remote));
  App app(data);
  // The connect button lies below the bottom of the window, as with the
  // touch size of Android.
  QQuickWindow *window = app.load({1280, 480});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  auto *entry = window->findChild<QQuickItem *>(u"syncEntry"_s);
  QVERIFY(pages);
  QVERIFY(entry);
  click(window, entry);
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());
  auto *page = window->findChild<QQuickItem *>(u"syncPage"_s);
  QVERIFY(page);
  const QList<QQuickItem *> urls = itemsNamed(page, u"remoteUrlField"_s);
  const QList<QQuickItem *> passwords = itemsNamed(page, u"passwordField"_s);
  auto *connect = window->findChild<QQuickItem *>(u"connectButton"_s);
  QCOMPARE(urls.size(), 1);
  QCOMPARE(passwords.size(), 1);
  QVERIFY(connect);
  QVERIFY(urls.constFirst()->setProperty("text", remote));
  QVERIFY(passwords.constFirst()->setProperty("text", u"token"_s));
  auto *fields = window->findChild<QQuickItem *>(u"syncFields"_s);
  QVERIFY(fields);
  scrollTo(fields, connect);
  QTRY_VERIFY(QRectF(QPointF(), window->size()).contains(sceneRect(connect)));
  QSignalSpy connected(&app.sync(), &SyncController::connected);

  click(window, connect);

  QVERIFY(connected.wait());
  QCOMPARE(passwords.constFirst()->property("text").toString(), QString());
}

void tst_App::resetShowsItsFilesFirst() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository =
      syncedRepository(data, QDir(data.path()).filePath(u"remote"_s), {});
  QVERIFY2(repository, errorOf(repository).constData());
  const QString note = data.filePath(*repository, u"a.md"_s);
  QVERIFY(writeFile(note, "local\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  auto *entry = window->findChild<QQuickItem *>(u"syncEntry"_s);
  QVERIFY(pages);
  QVERIFY(entry);
  QTRY_VERIFY(app.sync().isConfigured());
  click(window, entry);
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());
  auto *resetButton = window->findChild<QQuickItem *>(u"resetButton"_s);
  QVERIFY(resetButton);

  click(window, resetButton);

  QTRY_VERIFY(openResetDialog(window) != nullptr);
  QQuickItem *dialog = openResetDialog(window);
  QTRY_COMPARE(app.sync().resetFiles(), QStringList{u"a.md"_s});
  QCOMPARE(contentOf(note), "local\n"_ba);
  QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
  QTRY_COMPARE(contentOf(note), "# A\n"_ba);
}

void tst_App::resetButtonOpensOneDialog() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository =
      syncedRepository(data, QDir(data.path()).filePath(u"remote"_s), {});
  QVERIFY2(repository, errorOf(repository).constData());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  auto *entry = window->findChild<QQuickItem *>(u"syncEntry"_s);
  QVERIFY(pages);
  QVERIFY(entry);
  QTRY_VERIFY(app.sync().isConfigured());
  click(window, entry);
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());
  auto *resetButton = window->findChild<QQuickItem *>(u"resetButton"_s);
  QVERIFY(resetButton);
  QSignalSpy planned(&app.sync(), &SyncController::resetPlanned);

  click(window, resetButton);

  QVERIFY(planned.wait());
  const QList<QQuickItem *> dialogs =
      window->findChildren<QQuickItem *>(u"resetDialog"_s);
  QCOMPARE(dialogs.size(), 2);
  QTRY_VERIFY(std::ranges::any_of(dialogs, [](const QQuickItem *dialog) {
    return dialog->property("opened").toBool();
  }));
  QCOMPARE(std::ranges::count_if(dialogs,
                                 [](const QQuickItem *dialog) {
                                   return dialog->property("opened").toBool();
                                 }),
           1);
}

void tst_App::pullOnTheListStartsASyncWithItsTriggerOn() {
  const AppData data;
  QVERIFY(data.isValid());
  SyncSettings sync;
  sync.triggers.refresh = true;
  const auto repository =
      syncedRepository(data, QDir(data.path()).filePath(u"remote"_s), sync);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(app.sync().isConfigured());
  auto *refresh = window->findChild<QQuickItem *>(u"refreshButton"_s);
  QVERIFY(refresh);

  click(window, refresh);

  QTRY_VERIFY(app.sync().logLines().join(u'\n').contains(u"b.md"_s));
}

void tst_App::cancelledCloneLeavesNoRepository() {
  const AppData data;
  QVERIFY(data.isValid());
  const QString remote = QDir(data.path()).filePath(u"remote"_s);
  const auto repository = syncedRepository(data, remote, {});
  QVERIFY2(repository, errorOf(repository).constData());
  GitHubServer server;
  QVERIFY(server.isListening());
  listRepositories(server, {{u"octocat/journal"_s, remote}});
  App app(data, server.url());
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  QVERIFY(signIn(app, server));
  app.github().loadRepositories();
  QTRY_COMPARE(app.github().repositories()->count(), 1);
  QSignalSpy failed(&app.sync(), &SyncController::cloneFailed);

  app.github().clone(0);
  app.sync().cancelClone();

  QVERIFY(failed.wait());
  QTRY_COMPARE(app.workspace().repositories().size(), 1);
  QCOMPARE(repositoryFolders(data), 1);
}

void tst_App::pickerAsksForATokenWithNoAccount() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));

  QVERIFY(openPicker(window));

  auto *signInButton = window->findChild<QQuickItem *>(u"pickerSignIn"_s);
  auto *list = window->findChild<QQuickItem *>(u"gitHubRepositoryList"_s);
  QVERIFY(signInButton);
  QVERIFY(list);
  QTRY_VERIFY(signInButton->isVisible());
  QVERIFY(!list->isVisible());
}

void tst_App::filterNarrowsTheList() {
  const AppData data;
  QVERIFY(data.isValid());
  GitHubServer server;
  QVERIFY(server.isListening());
  listRepositories(server, {{u"octocat/notes"_s, u"/nowhere/notes"_s},
                            {u"octo-org/Recipes"_s, u"/nowhere/recipes"_s},
                            {u"octocat/journal"_s, u"/nowhere/journal"_s}});
  App app(data, server.url());
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(signIn(app, server));
  QVERIFY(openPicker(window));
  auto *list = window->findChild<QQuickItem *>(u"gitHubRepositoryList"_s);
  auto *filter = window->findChild<QQuickItem *>(u"gitHubFilter"_s);
  QVERIFY(list);
  QVERIFY(filter);
  QTRY_COMPARE(list->property("count").toInt(), 3);
  click(window, filter);
  QTRY_VERIFY(filter->hasActiveFocus());

  for (const char character : "rec"_L1) {
    QTest::keyClick(window, character);
  }

  QTRY_COMPARE(list->property("count").toInt(), 1);
}

void tst_App::publishSetsTheRemoteAndPushes() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  QVERIFY(data.put(*notes, u"a.md"_s, "# A\n"));
  const QString remote = QDir(data.path()).filePath(u"remote"_s);
  QVERIFY(makeBareRemote(remote));
  GitHubServer server;
  QVERIFY(server.isListening());
  answerCreate(server, remote);
  App app(data, server.url());
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  QVERIFY(signIn(app, server));
  QSignalSpy published(&app.github(), &GitHubController::published);

  app.github().publish(u"notes"_s);

  QVERIFY(published.wait());
  QVERIFY(app.sync().isConfigured());
  const QString copy = QDir(data.path()).filePath(u"copy"_s);
  const auto cloned =
      GitRepository::clone({.url = remote, .branch = u"main"_s}, copy, {});
  QVERIFY2(cloned, errorOf(cloned).constData());
  QCOMPARE(contentOf(QDir(copy).filePath(u"a.md"_s)), "# A\n"_ba);
}

void tst_App::failedPublishLeavesNoRemote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  QVERIFY(data.put(*notes, u"a.md"_s, "# A\n"));
  GitHubServer server;
  QVERIFY(server.isListening());
  answerCreate(server, QDir(data.path()).filePath(u"nowhere"_s));
  App app(data, server.url());
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  QVERIFY(signIn(app, server));
  QSignalSpy failed(&app.github(), &GitHubController::failed);

  app.github().publish(u"notes"_s);

  QVERIFY(failed.wait());
  QCOMPARE(server.requests().last().method, "POST"_ba);
  QVERIFY(!app.sync().isConfigured());
  const auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  QVERIFY(registry->repositories().constFirst().sync.remoteUrl.isEmpty());
}

// A login in the configuration with no token in the store showed the account
// as signed in, with no button to sign in again.
void tst_App::lostTokenSignsOut_data() {
  QTest::addColumn<bool>("creates");
  QTest::newRow("list") << false;
  QTest::newRow("new repository") << true;
}

void tst_App::lostTokenSignsOut() {
  QFETCH(const bool, creates);
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  app.configuration().setGitHubAccount(
      {.login = u"octocat"_s, .name = {}, .email = {}});
  QVERIFY(app.github().isSignedIn());

  if (creates) {
    app.github().createAndClone(u"notes"_s);
  } else {
    app.github().loadRepositories();
  }

  QTRY_VERIFY(!app.github().isSignedIn());
  QVERIFY(app.configuration().gitHubAccount().login.isEmpty());
}

// A sign-out while the sign-in waited for GitHub: the late answer signed the
// account in again, with its token.
void tst_App::signOutDuringASignInWins() {
  const AppData data;
  QVERIFY(data.isValid());
  GitHubServer server;
  QVERIFY(server.isListening());
  server.on("GET", "/user",
            {.status = 200,
             .headers = {},
             .body = R"({"login":"octocat","name":"The Octocat",)"
                     R"("email":"octocat@example.com"})"});
  server.hold();
  App app(data, server.url());
  app.github().signIn(u"ghp_t0kenOfTheTest"_s);
  QTRY_COMPARE(server.requests().size(), 1);

  app.github().signOut();
  QCoreApplication::processEvents();
  server.release();

  QTRY_VERIFY(!app.github().isBusy());
  QVERIFY(!app.github().isSignedIn());
  QTRY_VERIFY(app.secrets().read(gitHubTokenKey()).result()->isEmpty());
}

void tst_App::syncAfterSignOutAsksForAToken() {
  const AppData data;
  QVERIFY(data.isValid());
  SyncSettings sync;
  sync.credential = CredentialKind::GitHub;
  sync.userName = u"octocat"_s;
  const auto repository =
      syncedRepository(data, QDir(data.path()).filePath(u"remote"_s), sync);
  QVERIFY2(repository, errorOf(repository).constData());
  GitHubServer server;
  QVERIFY(server.isListening());
  App app(data, server.url());
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(signIn(app, server));
  app.github().signOut();
  QTRY_VERIFY(!app.github().isSignedIn());
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  auto *entry = window->findChild<QQuickItem *>(u"syncEntry"_s);
  QVERIFY(pages);
  QVERIFY(entry);
  QTRY_VERIFY(app.sync().isConfigured());
  click(window, entry);
  QTRY_COMPARE(pages->property("depth").toInt(), 2);

  app.sync().syncNow();

  QTRY_COMPARE(app.sync().state(), SyncController::State::Failed);
  auto *signInButton = window->findChild<QQuickItem *>(u"syncSignIn"_s);
  QVERIFY(signInButton);
  QTRY_VERIFY(signInButton->isVisible());
}

void tst_App::titleOfACloneIsFree() {
  const AppData data;
  QVERIFY(data.isValid());
  const QString remote = QDir(data.path()).filePath(u"remote"_s);
  const auto repository = syncedRepository(data, remote, {});
  QVERIFY2(repository, errorOf(repository).constData());
  GitHubServer server;
  QVERIFY(server.isListening());
  listRepositories(server, {{u"octocat/notes"_s, remote}});
  App app(data, server.url());
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  QVERIFY(signIn(app, server));
  app.github().loadRepositories();
  QTRY_COMPARE(app.github().repositories()->count(), 1);
  QSignalSpy cloned(&app.sync(), &SyncController::cloned);

  app.github().clone(0);

  QVERIFY(cloned.wait());
  const QList<Repository> &repositories = app.workspace().repositories();
  QCOMPARE(repositories.size(), 2);
  QCOMPARE_NE(comparisonKey(repositories.at(0).title),
              comparisonKey(repositories.at(1).title));
  QCOMPARE(repositories.at(1).sync.credential, CredentialKind::GitHub);
}

void tst_App::cancelledCreateLeavesNoRepository() {
  const AppData data;
  QVERIFY(data.isValid());
  const QString remote = QDir(data.path()).filePath(u"remote"_s);
  const auto repository = syncedRepository(data, remote, {});
  QVERIFY2(repository, errorOf(repository).constData());
  GitHubServer server;
  QVERIFY(server.isListening());
  answerCreate(server, remote);
  App app(data, server.url());
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  QVERIFY(signIn(app, server));
  QSignalSpy failed(&app.sync(), &SyncController::cloneFailed);

  app.github().createAndClone(u"notes"_s);
  app.sync().cancelClone();

  QVERIFY(failed.wait());
  QTRY_COMPARE(app.workspace().repositories().size(), 1);
  QCOMPARE(repositoryFolders(data), 1);
}

void tst_App::cloneDialogTakesTheCommitterOfTheAccount() {
  const AppData data;
  QVERIFY(data.isValid());
  GitHubServer server;
  QVERIFY(server.isListening());
  App app(data, server.url());
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(signIn(app, server));
  auto *dialog = window->findChild<QQuickItem *>(u"cloneDialog"_s);
  QVERIFY(dialog);

  QVERIFY(QMetaObject::invokeMethod(dialog, "open"));

  QTRY_VERIFY(dialog->property("opened").toBool());
  auto *committer = dialog->findChild<QQuickItem *>(u"committerName"_s);
  QVERIFY(committer);
  QCOMPARE(committer->property("text").toString(), u"The Octocat"_s);
}

void tst_App::setupFormFollowsTheUrlKind() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *dialog = window->findChild<QQuickItem *>(u"cloneDialog"_s);
  QVERIFY(dialog);
  QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
  QTRY_VERIFY(dialog->property("opened").toBool());
  auto *url = dialog->findChild<QQuickItem *>(u"remoteUrlField"_s);
  auto *password = dialog->findChild<QQuickItem *>(u"passwordField"_s);
  auto *privateKey = dialog->findChild<QQuickItem *>(u"privateKeyField"_s);
  QVERIFY(url);
  QVERIFY(password);
  QVERIFY(privateKey);

  QVERIFY(url->setProperty("text", u"git@example.com:/srv/notes.git"_s));

  QTRY_VERIFY(!password->isVisible());
  QVERIFY(privateKey->isVisible());

  QVERIFY(url->setProperty("text", u"https://example.com/notes.git"_s));

  QTRY_VERIFY(password->isVisible());
  QVERIFY(!privateKey->isVisible());
}

void tst_App::hostKeyDialogShowsTheFingerprint() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  const QList<QByteArray> line =
      QByteArray(testkeys::ed25519OpenSsh.publicLine.latin1()).split(' ');
  const HostKey key{.host = u"[127.0.0.1]:2222"_s,
                    .type = QString::fromLatin1(line.at(0)),
                    .key = QByteArray::fromBase64(line.at(1))};

  QFuture<bool> answer = app.service().askHostKey(key);

  auto *dialog = window->findChild<QQuickItem *>(u"hostKeyDialog"_s);
  QVERIFY(dialog);
  QTRY_VERIFY(dialog->property("opened").toBool());
  auto *host = dialog->findChild<QQuickItem *>(u"hostKeyHost"_s);
  auto *fingerprint = dialog->findChild<QQuickItem *>(u"hostKeyFingerprint"_s);
  QVERIFY(host);
  QVERIFY(fingerprint);
  QCOMPARE(host->property("text").toString(), u"[127.0.0.1]:2222"_s);
  // As `ssh-keygen -l` prints it.
  QCOMPARE(fingerprint->property("text").toString(),
           u"SHA256:SnbPnH+6NMAgaB+bkkzL0GPLmdfswsPn4bCcc2C83So"_s);
  QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
  QTRY_VERIFY(answer.isFinished());
  QVERIFY(answer.result());
}

void tst_App::sshKeyChangesOnTheSyncPage() {
  const AppData data;
  QVERIFY(data.isValid());
  const AppPaths paths(data.path());
  const auto first = KeyManager::generate(u"A"_s, thursdayMorning());
  const auto second = KeyManager::generate(u"B"_s, thursdayMorning());
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY2(second, errorOf(second).constData());
  QVERIFY(KeyManager::add(paths, first->key));
  QVERIFY(KeyManager::add(paths, second->key));
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  SyncSettings sync;
  sync.remoteUrl = u"git@example.com:notes.git"_s;
  sync.credential = CredentialKind::Ssh;
  sync.sshKey = first->key.id;
  auto registry = RepositoryRegistry::load(paths, noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  QVERIFY(registry->setSync(repository->id, sync));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  KeyListModel *keys = app.sync().keys();
  QTRY_COMPARE(keys->rowCount(), 2);
  keys->remove(first->key.id);
  QTRY_COMPARE(keys->rowCount(), 1);
  auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  auto *entry = window->findChild<QQuickItem *>(u"syncEntry"_s);
  QVERIFY(pages);
  QVERIFY(entry);
  click(window, entry);
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());
  auto *page = window->findChild<QQuickItem *>(u"syncPage"_s);
  QVERIFY(page);
  const QList<QQuickItem *> boxes = itemsNamed(page, u"sshKeyBox"_s);
  QCOMPARE(boxes.size(), 1);
  QTRY_COMPARE(boxes.constFirst()->property("currentIndex").toInt(), 0);
  auto *change = window->findChild<QQuickItem *>(u"changeKeyButton"_s);
  QVERIFY(change);
  auto *fields = window->findChild<QQuickItem *>(u"syncFields"_s);
  QVERIFY(fields);
  scrollTo(fields, change);
  QTRY_VERIFY(QRectF(QPointF(), window->size()).contains(sceneRect(change)));

  click(window, change);

  QTRY_COMPARE(app.workspace().repositories().constFirst().sync.sshKey,
               second->key.id);
}

// The secrets of a pasted SSH key stayed in the store after a switch to a key
// of the key manager.
void tst_App::switchToAManagedKeyRemovesThePastedKey() {
  const AppData data;
  QVERIFY(data.isValid());
  const AppPaths paths(data.path());
  const auto managed = KeyManager::generate(u"A"_s, thursdayMorning());
  QVERIFY2(managed, errorOf(managed).constData());
  QVERIFY(KeyManager::add(paths, managed->key));
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  SyncSettings sync;
  sync.remoteUrl = u"git@example.com:notes.git"_s;
  sync.credential = CredentialKind::Ssh;
  sync.sshKey = repository->id;
  auto registry = RepositoryRegistry::load(paths, noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  QVERIFY(registry->setSync(repository->id, sync));
  App app(data);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  std::ignore = app.secrets().write(privateKeyKey(repository->id), u"key"_s);
  std::ignore =
      app.secrets().write(passphraseKey(repository->id), u"passphrase"_s);

  app.sync().changeKey({{u"sshKey"_s, managed->key.id.toString()}});

  QTRY_COMPARE(app.workspace().repositories().constFirst().sync.sshKey,
               managed->key.id);
  QTRY_VERIFY(
      app.secrets().read(privateKeyKey(repository->id)).result()->isEmpty());
  QVERIFY(
      app.secrets().read(passphraseKey(repository->id)).result()->isEmpty());
}

// A switch to a managed key whose save failed removed the pasted key that the
// repository still names.
void tst_App::failedSaveOfAKeySwitchKeepsThePastedKey() {
  const AppData data;
  QVERIFY(data.isValid());
  const AppPaths paths(data.path());
  const auto managed = KeyManager::generate(u"A"_s, thursdayMorning());
  QVERIFY2(managed, errorOf(managed).constData());
  QVERIFY(KeyManager::add(paths, managed->key));
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  SyncSettings sync;
  sync.remoteUrl = u"git@example.com:notes.git"_s;
  sync.credential = CredentialKind::Ssh;
  sync.sshKey = repository->id;
  auto registry = RepositoryRegistry::load(paths, noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  QVERIFY(registry->setSync(repository->id, sync));
  App app(data);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  std::ignore = app.secrets().write(privateKeyKey(repository->id), u"key"_s);
  std::ignore =
      app.secrets().write(passphraseKey(repository->id), u"passphrase"_s);
  const PermissionChange readOnly(data.path(), QFileDevice::ReadOwner |
                                                   QFileDevice::ExeOwner);
  QVERIFY(readOnly.isSet());
  QSignalSpy failed(&app.sync(), &SyncController::failed);

  app.sync().changeKey({{u"sshKey"_s, managed->key.id.toString()}});

  QVERIFY(failed.wait());
  QCOMPARE(app.workspace().repositories().constFirst().sync.sshKey,
           repository->id);
  QCOMPARE(*app.secrets().read(privateKeyKey(repository->id)).result(),
           u"key"_s);
  QCOMPARE(*app.secrets().read(passphraseKey(repository->id)).result(),
           u"passphrase"_s);
}

void tst_App::secondHostKeyQuestionWaitsForItsAnswer() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  const QList<QByteArray> first =
      QByteArray(testkeys::ed25519OpenSsh.publicLine.latin1()).split(' ');
  const QList<QByteArray> second =
      QByteArray(testkeys::ecdsaPem.publicLine.latin1()).split(' ');
  QFuture<bool> firstAnswer = app.service().askHostKey(
      hostKeyOf(u"one.example.com"_s, QByteArray::fromBase64(first.at(1))));
  QFuture<bool> secondAnswer = app.service().askHostKey(
      hostKeyOf(u"two.example.com"_s, QByteArray::fromBase64(second.at(1))));
  auto *dialog = window->findChild<QQuickItem *>(u"hostKeyDialog"_s);
  QVERIFY(dialog);
  auto *host = dialog->findChild<QQuickItem *>(u"hostKeyHost"_s);
  QVERIFY(host);
  QTRY_VERIFY(dialog->property("opened").toBool());
  QCOMPARE(host->property("text").toString(), u"one.example.com"_s);

  QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));

  QTRY_VERIFY(firstAnswer.isFinished());
  QVERIFY(firstAnswer.result());
  QTRY_VERIFY(dialog->property("opened").toBool());
  QCOMPARE(host->property("text").toString(), u"two.example.com"_s);
  // The deferred calls of the dialog run.
  QTest::qWait(200);
  QVERIFY(!secondAnswer.isFinished());
  QVERIFY(dialog->property("opened").toBool());
}

void tst_App::importDialogForgetsTheKey() {
  const AppData data;
  QVERIFY(data.isValid());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *page = openKeyManager(window);
  QVERIFY(page);
  auto *dialog = page->findChild<QQuickItem *>(u"importKeyDialog"_s);
  auto *name = page->findChild<QQuickItem *>(u"importKeyName"_s);
  auto *text = page->findChild<QQuickItem *>(u"importKeyText"_s);
  auto *passphrase = page->findChild<QQuickItem *>(u"importKeyPassphrase"_s);
  QVERIFY(dialog);
  QVERIFY(name);
  QVERIFY(text);
  QVERIFY(passphrase);
  const TestSshKey &key = testkeys::ecdsaPemWithPassphrase;
  QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
  QTRY_VERIFY(dialog->property("opened").toBool());
  QVERIFY(name->setProperty("text", u"Laptop"_s));
  QVERIFY(text->setProperty("text", QString(key.privateKey)));
  QVERIFY(passphrase->setProperty("text", QString(key.passphrase)));

  QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));

  QTRY_COMPARE(app.sync().keys()->rowCount(), 1);
  QTRY_COMPARE(text->property("text").toString(), QString());
  QCOMPARE(passphrase->property("text").toString(), QString());

  QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
  QTRY_VERIFY(dialog->property("opened").toBool());
  QVERIFY(text->setProperty("text", QString(key.privateKey)));
  QVERIFY(passphrase->setProperty("text", QString(key.passphrase)));

  QVERIFY(QMetaObject::invokeMethod(dialog, "close"));

  QTRY_COMPARE(text->property("text").toString(), QString());
  QCOMPARE(passphrase->property("text").toString(), QString());
}

void tst_App::removeTakesTheKeyThatTheDialogNamed() {
  const AppData data;
  QVERIFY(data.isValid());
  const AppPaths paths(data.path());
  QList<SshKey> made;
  for (const QString &name : {u"A"_s, u"B"_s, u"C"_s}) {
    const auto pair = KeyManager::generate(name, thursdayMorning());
    QVERIFY2(pair, errorOf(pair).constData());
    QVERIFY(KeyManager::add(paths, pair->key));
    made.append(pair->key);
  }
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *page = openKeyManager(window);
  QVERIFY(page);
  KeyListModel *keys = app.sync().keys();
  QTRY_COMPARE(keys->rowCount(), 3);
  QTRY_COMPARE(itemsNamed(page, u"keyRow"_s).size(), 3);
  const QList<QQuickItem *> rows = itemsNamed(page, u"keyRow"_s);
  auto *removeB = rows.at(1)->findChild<QQuickItem *>(u"removeKeyButton"_s);
  auto *dialog = page->findChild<QQuickItem *>(u"removeKeyDialog"_s);
  QVERIFY(removeB);
  QVERIFY(dialog);
  click(window, removeB);
  QTRY_VERIFY(dialog->property("opened").toBool());
  // The list changes while the dialog is open.
  QVERIFY(app.workspace().removeSshKey(made.at(0).id).result());
  keys->load();
  QTRY_COMPARE(keys->rowCount(), 2);

  QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));

  QTRY_COMPARE(keys->rowCount(), 1);
  QCOMPARE(keys->data(keys->index(0), KeyListModel::NameRole).toString(),
           u"C"_s);
}

// IMP-04: the test of the size reads no byte of the file.
void tst_App::largeFileAsksFirst() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QTemporaryDir camera;
  QVERIFY(camera.isValid());
  const QString video = camera.filePath(u"video.mov"_s);
  QVERIFY(writeLargeFile(video));
  // The stop of a copy at 100 MiB asks too. A copy of an unreadable file
  // fails at once and asks nothing.
  QVERIFY(QFile::setPermissions(video, QFileDevice::WriteOwner));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *importer = window->findChild<ImportController *>(u"importer"_s);
  auto *question = window->findChild<QQuickItem *>(u"importQuestion"_s);
  QVERIFY(importer);
  QVERIFY(question);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());

  importer->importUrls({QUrl::fromLocalFile(video)}, {});

  QTRY_VERIFY(question->property("opened").toBool());
  QCOMPARE(QDir(data.filePath(*repository, {}))
               .entryList({u"*video.mov*"_s}, QDir::Files | QDir::Hidden),
           QStringList());
}

// IMP-04: a stream with no size asks at 100 MiB, after an earlier answer
// allowed a large file.
void tst_App::answerWithoutThemKeepsAnAllowedFile() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QTemporaryDir camera;
  QVERIFY(camera.isValid());
  const QString video = camera.filePath(u"video2.mov"_s);
  QVERIFY(writeLargeFile(video));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *importer = window->findChild<ImportController *>(u"importer"_s);
  QVERIFY(importer);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  const auto stop = qScopeGuard([importer] {
    importer->cancel();
    std::ignore = QTest::qWaitFor([importer] { return !importer->running(); });
  });
  // An endless stream with no size.
  importer->importUrls(
      {QUrl::fromLocalFile(u"/dev/zero"_s), QUrl::fromLocalFile(video)}, {});
  QTRY_COMPARE(importer->largeFiles(), QStringList{u"video2.mov"_s});
  importer->importLargeFiles(true);
  QTRY_COMPARE(importer->largeFiles(), QStringList{u"zero"_s});

  importer->importLargeFiles(false);

  QTRY_VERIFY_WITH_TIMEOUT(!importer->running(), 30000);
  QVERIFY(QFile::exists(data.filePath(*repository, u"video2.mov"_s)));
}

// IMP-04: a switch of repository ends the import while its question is open.
void tst_App::importQuestionClosesWithItsImport() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  const QString notesId = notes->id.toString(QUuid::WithoutBraces);
  const QString archiveId = archive->id.toString(QUuid::WithoutBraces);
  const QTemporaryDir camera;
  QVERIFY(camera.isValid());
  const QString video = camera.filePath(u"video.mov"_s);
  QVERIFY(writeLargeFile(video));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *importer = window->findChild<ImportController *>(u"importer"_s);
  auto *question = window->findChild<QQuickItem *>(u"importQuestion"_s);
  QVERIFY(importer);
  QVERIFY(question);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  importer->importUrls({QUrl::fromLocalFile(video)}, {});
  QTRY_VERIFY(question->property("opened").toBool());

  app.workspace().setRepositoryId(
      app.workspace().repositoryId() == notesId ? archiveId : notesId);

  QTRY_VERIFY(!importer->running());
  QTRY_VERIFY(!question->property("opened").toBool());
}

void tst_App::dropOnAFolderGoesIntoIt() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Projects/plan.md"_s, "# Plan\n"));
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  const QTemporaryDir camera;
  QVERIFY(camera.isValid());
  QVERIFY(writeFile(camera.filePath(u"photo.jpg"_s), "photo"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 2);
  const QQuickItem *folderRow = rowAt(list, 0);
  QVERIFY(folderRow);
  QMimeData mime;
  mime.setUrls({QUrl::fromLocalFile(camera.filePath(u"photo.jpg"_s))});
  const QPointF center = sceneRect(folderRow).center();

  QDragEnterEvent enter(center, Qt::CopyAction, &mime, Qt::LeftButton,
                        Qt::NoModifier);
  QCoreApplication::sendEvent(window, &enter);
  QDragMoveEvent move(center, Qt::CopyAction, &mime, Qt::LeftButton,
                      Qt::NoModifier);
  QCoreApplication::sendEvent(window, &move);
  QDropEvent drop(center, Qt::CopyAction, &mime, Qt::LeftButton,
                  Qt::NoModifier);
  QCoreApplication::sendEvent(window, &drop);

  const QString inFolder = data.filePath(*repository, u"Projects/photo.jpg"_s);
  const QString inRoot = data.filePath(*repository, u"photo.jpg"_s);
  QTRY_VERIFY(QFile::exists(inFolder) || QFile::exists(inRoot));
  QVERIFY(QFile::exists(inFolder));
  QVERIFY(!QFile::exists(inRoot));
}

// The copy of a FIFO waits for a writer, as the copy of a large file takes
// its time.
void tst_App::saveRunsDuringAnImport() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  const QTemporaryDir camera;
  QVERIFY(camera.isValid());
  const QByteArray fifo = QFile::encodeName(camera.filePath(u"video.mov"_s));
  if (::mkfifo(fifo.constData(), S_IRUSR | S_IWUSR) != 0) {
    QSKIP("No FIFO");
  }
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *importer = window->findChild<ImportController *>(u"importer"_s);
  QVERIFY(importer);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  // A writer that opens and closes the FIFO ends the wait of the copy.
  const auto unblock = qScopeGuard([importer, &fifo] {
    importer->cancel();
    std::ignore = QTest::qWaitFor([importer, &fifo] {
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
      const int writer = ::open(fifo.constData(), O_WRONLY | O_NONBLOCK);
      if (writer >= 0) {
        ::close(writer);
      }
      return !importer->running();
    });
  });
  importer->importUrls({QUrl::fromLocalFile(QFile::decodeName(fifo))}, {});
  QTRY_COMPARE(importer->current(), u"video.mov"_s);

  auto saved = saveDocument(app.workspace(), u"note.md"_s, "# Note\n\nMore\n");

  QTRY_VERIFY(saved.isFinished());
  QVERIFY2(saved.result(), errorOf(saved.result()).constData());
  QVERIFY(importer->running());
}

void tst_App::importedNoteIsInTheSearch() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QTemporaryDir camera;
  QVERIFY(camera.isValid());
  QVERIFY(writeFile(camera.filePath(u"found.md"_s), "# Found\n\nzebracorn\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *importer = window->findChild<ImportController *>(u"importer"_s);
  SearchResultModel *results = searchResultsOf(window);
  QVERIFY(importer);
  QVERIFY(results);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());

  importer->importUrls({QUrl::fromLocalFile(camera.filePath(u"found.md"_s))},
                       {});

  QTRY_VERIFY(QFile::exists(data.filePath(*repository, u"found.md"_s)));
  QTRY_VERIFY(!importer->running());
  QVERIFY(typeSearch(window, "zebracorn"_L1));
  QTest::keyClick(window, Qt::Key_Return);
  QTRY_COMPARE(results->count(), 1);
}

void tst_App::importedPdfIsInTheSearch() {
#ifndef QTZETTEL_FORMAT_PDF
  QSKIP("The build has no format for PDF files");
#endif
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QTemporaryDir camera;
  QVERIFY(camera.isValid());
  QVERIFY(writeFile(camera.filePath(u"outline.pdf"_s),
                    resourceBytes(u":/data/pdf/outline.pdf"_s)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *importer = window->findChild<ImportController *>(u"importer"_s);
  QVERIFY(importer);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());

  importer->importUrls({QUrl::fromLocalFile(camera.filePath(u"outline.pdf"_s))},
                       {});

  QTRY_VERIFY(!importer->running());
  QTRY_COMPARE(hitsOf(app.workspace(), u"quarter"_s), 1);
}

void tst_App::linkGoesToItsPage() {
#ifndef QTZETTEL_FORMAT_PDF
  QSKIP("The build has no format for PDF files");
#endif
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(
      data.put(*repository, u"today.md"_s, "[The plan](plan.pdf#page=12)\n"));
  QVERIFY(data.put(*repository, u"plan.pdf"_s, blankPdf(20)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *view = viewOfNote(app, window, u"today.md"_s);
  QVERIFY(view);
  QTRY_COMPARE(view->property("count").toInt(), 1);
  QQuickItem *row = rowAt(view, 0);
  QVERIFY(row);
  auto *text = row->findChild<QQuickItem *>(u"rowText"_s);
  QVERIFY(text);

  QVERIFY(clickLink(window, text));

  QTRY_COMPARE(app.workspace().documentPath(), u"plan.pdf"_s);
  QTRY_COMPARE(pdfPageOf(window), 11);
}

void tst_App::searchResultOpensAtItsMatch() {
#ifndef QTZETTEL_FORMAT_PDF
  QSKIP("The build has no format for PDF files");
#endif
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"outline.pdf"_s,
                   resourceBytes(u":/data/pdf/outline.pdf"_s)));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *search = window->findChild<QObject *>(u"search"_s);
  SearchResultModel *results = searchResultsOf(window);
  QVERIFY(search);
  QVERIFY(results);
  // The second pass read the text of the file.
  QTRY_COMPARE(hitsOf(app.workspace(), u"bottom"_s), 1);
  QVERIFY(typeSearch(window, "bottom"_L1));
  QTest::keyClick(window, Qt::Key_Return);
  QTRY_COMPARE(results->count(), 1);

  QVERIFY(QMetaObject::invokeMethod(search, "openResult", Q_ARG(int, 0)));

  QTRY_COMPARE(app.workspace().documentPath(), u"outline.pdf"_s);
  // The pane loads the view after the change of the document.
  const auto findField = [window] {
    return window->findChild<QObject *>(u"pdfFindField"_s);
  };
  QTRY_VERIFY(findField() != nullptr);
  QTRY_COMPARE(findField()->property("text").toString(), u"bottom"_s);
  QTRY_COMPARE(pdfPageOf(window), 2);
}

// NFR-11
void tst_App::returnOnATableGivesItTheKeys() {
#ifndef QTZETTEL_FORMAT_CSV
  QSKIP("The option QTZETTEL_FORMAT_CSV is off");
#else
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  QVERIFY(data.put(*repository, u"data.csv"_s, "a,b\n1,2\n3,4\n",
                   thursdayMorning()));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 2);
  const auto *notes = list->property("model").value<NoteListModel *>();
  QVERIFY(notes);
  QVERIFY(list->setProperty("currentIndex", notes->rowOf(u"data.csv"_s)));
  list->forceActiveFocus();

  QTest::keyClick(window, Qt::Key_Return);

  QTRY_COMPARE(app.workspace().documentPath(), u"data.csv"_s);
  QTRY_VERIFY2(focusIsIn(window, u"csvTable"_s), qPrintable(focusName(window)));
  const auto *session = window->findChild<CsvSession *>();
  QVERIFY(session);
  const auto *table = window->findChild<QQuickItem *>(u"csvTable"_s);
  QVERIFY(table);
  QTRY_COMPARE(table->property("rows").toInt(), 2);
  QTest::keyClick(window, Qt::Key_Down);
  QTRY_VERIFY(session->hasCurrent());
  QCOMPARE(app.workspace().documentPath(), u"data.csv"_s);
#endif
}

// NFR-11
void tst_App::tabReachesTheSidebarAndTheNoteList() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  const auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 1);

  QStringList reached;
  for (int step = 0; step < 60; ++step) {
    QTest::keyClick(window, Qt::Key_Tab);
    reached.append(focusName(window));
  }

  QVERIFY2(reached.contains(u"noteList"_s), qPrintable(reached.join(u", "_s)));
  QVERIFY2(reached.contains(u"settingsEntry"_s),
           qPrintable(reached.join(u", "_s)));
}

// NFR-11: under 600 px the list hides when a note opens.
void tst_App::tapOnARowAt360GivesTheViewTheKeys() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  App app(data);
  QQuickWindow *window = app.load({360, 640});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 1);
  const QQuickItem *row = rowAt(list, 0);
  QVERIFY(row);

  click(window, row);

  QTRY_COMPARE(app.workspace().documentPath(), u"a.md"_s);
  QTRY_VERIFY2(focusIsIn(window, u"documentPane"_s),
               qPrintable(focusName(window)));
}

// Ctrl+= is the key of Ctrl++ without Shift on a US keyboard.
void tst_App::equalKeyZoomsTheNoteIn() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\nText\n", thursdayMorning()));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setDocumentPath(u"a.md"_s);
  QQuickItem *view = nullptr;
  QVERIFY(QTest::qWaitFor([window, &view] {
    view = window->findChild<QQuickItem *>(u"markdownView"_s);
    return view != nullptr && view->isVisible();
  }));
  const qreal zoom = view->property("zoom").toReal();

  QTest::keyClick(window, Qt::Key_Equal, Qt::ControlModifier);

  QTRY_VERIFY(view->property("zoom").toReal() > zoom);
}

// NFR-11
void tst_App::backKeyGoesBackOneStepAt360() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  App app(data);
  QQuickWindow *window = app.load({360, 640});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *shell = window->findChild<QObject *>(u"shell"_s);
  const auto *drawer = window->findChild<QObject *>(u"sidebarDrawer"_s);
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  const auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  auto *info = window->findChild<QObject *>(u"noteInfoDialog"_s);
  QVERIFY(shell);
  QVERIFY(drawer);
  QVERIFY(sidebar);
  QVERIFY(pages);
  QVERIFY(info);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setDocumentPath(u"a.md"_s);
  QTRY_VERIFY(window->findChild<QQuickItem *>(u"documentPane"_s)->isVisible());
  QVERIFY(QMetaObject::invokeMethod(info, "open"));
  QTRY_VERIFY(info->property("opened").toBool());

  // A dialog, then the note.
  QVERIFY(pressBack(window));
  QTRY_VERIFY(!popupShows(window));
  QCOMPARE(app.workspace().documentPath(), u"a.md"_s);
  QVERIFY(pressBack(window));
  QTRY_COMPARE(app.workspace().documentPath(), QString());

  // The drawer, then a page.
  QVERIFY(QMetaObject::invokeMethod(sidebar, "settingsRequested"));
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());
  QVERIFY(shell->setProperty("sidebarOpen", true));
  QTRY_VERIFY(drawer->property("opened").toBool());
  QVERIFY(pressBack(window));
  QTRY_VERIFY(!popupShows(window));
  QCOMPARE(pages->property("depth").toInt(), 2);
  QVERIFY(pressBack(window));
  QTRY_COMPARE(pages->property("depth").toInt(), 1);

  // The root lets Android leave.
  QTRY_VERIFY(!pages->property("busy").toBool());
  QVERIFY(!pressBack(window));
}

// NFR-11
void tst_App::returnOnAFileOfAnotherTypeKeepsTheKeysInTheList() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  QVERIFY(data.put(*repository, u"data.xyz"_s, "x", thursdayMorning()));
  UrlCatcher catcher;
  QDesktopServices::setUrlHandler(u"file"_s, &catcher, "open");
  const auto unset =
      qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"file"_s); });
  App app(data);
  app.configuration().setShowsOtherFiles(true);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 2);
  const auto *notes = list->property("model").value<NoteListModel *>();
  QVERIFY(notes);
  QVERIFY(list->setProperty("currentIndex", notes->rowOf(u"data.xyz"_s)));
  list->forceActiveFocus();

  QTest::keyClick(window, Qt::Key_Return);

  QTRY_COMPARE(catcher.urls().size(), 1);
  QVERIFY2(focusIsIn(window, u"noteList"_s), qPrintable(focusName(window)));
}

// NFR-11
void tst_App::listTakesTheKeysBackWhenTheNoteClosesAt360() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n", thursdayMorning()));
  App app(data);
  QQuickWindow *window = app.load({360, 640});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *list = window->findChild<QQuickItem *>(u"noteList"_s);
  QVERIFY(list);
  QTRY_COMPARE(list->property("count").toInt(), 2);
  QVERIFY(list->setProperty("currentIndex", 0));
  list->forceActiveFocus();
  QTest::keyClick(window, Qt::Key_Return);
  QTRY_VERIFY(!app.workspace().documentPath().isEmpty());
  QTRY_VERIFY2(focusIsIn(window, u"documentPane"_s),
               qPrintable(focusName(window)));

  QVERIFY(pressBack(window));
  QTRY_VERIFY(list->isVisible());
  QTest::keyClick(window, Qt::Key_Down);

  QCOMPARE(list->property("currentIndex").toInt(), 1);
}

// NFR-11: Android repeats the press of a held key.
void tst_App::heldBackKeyTakesOneStepAndKeepsTheApp() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  const auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  QVERIFY(sidebar);
  QVERIFY(pages);
  QVERIFY(QMetaObject::invokeMethod(sidebar, "settingsRequested"));
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());

  QKeyEvent press(QEvent::KeyPress, Qt::Key_Back, Qt::NoModifier);
  QCoreApplication::sendEvent(window, &press);
  QVERIFY(press.isAccepted());
  QTRY_COMPARE(pages->property("depth").toInt(), 1);
  QTRY_VERIFY(!pages->property("busy").toBool());
  for (int repeat = 0; repeat < 3; ++repeat) {
    QKeyEvent release(QEvent::KeyRelease, Qt::Key_Back, Qt::NoModifier,
                      QString(), true);
    QCoreApplication::sendEvent(window, &release);
    QKeyEvent again(QEvent::KeyPress, Qt::Key_Back, Qt::NoModifier, QString(),
                    true);
    QCoreApplication::sendEvent(window, &again);
    QVERIFY(again.isAccepted());
  }
  QKeyEvent release(QEvent::KeyRelease, Qt::Key_Back, Qt::NoModifier);
  QCoreApplication::sendEvent(window, &release);

  QCOMPARE(pages->property("depth").toInt(), 1);
  QVERIFY(!pressBack(window));
}

// NFR-11: on Android 15 one press of the Back key of the emulator comes as
// press, press, release, release (measured on a Pixel 8a image).
void tst_App::backKeyPressedTwiceBeforeItsReleaseTakesOneStep() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  App app(data);
  QQuickWindow *window = app.load({360, 640});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  const auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  QVERIFY(sidebar);
  QVERIFY(pages);
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setDocumentPath(u"a.md"_s);
  QTRY_COMPARE(app.workspace().documentPath(), u"a.md"_s);
  QVERIFY(QMetaObject::invokeMethod(sidebar, "settingsRequested"));
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());

  QList<bool> accepted;
  accepted.reserve(4);
  for (const QEvent::Type type : {QEvent::KeyPress, QEvent::KeyPress,
                                  QEvent::KeyRelease, QEvent::KeyRelease}) {
    QKeyEvent event(type, Qt::Key_Back, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &event);
    accepted.append(event.isAccepted());
  }

  QCOMPARE(accepted, QList<bool>({true, true, true, true}));
  QTRY_COMPARE(pages->property("depth").toInt(), 1);
  QCOMPARE(app.workspace().documentPath(), u"a.md"_s);
}

// NFR-11: a release that went to another window.
void tst_App::backKeyActsAfterTheWindowLostARelease() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  auto *sidebar = window->findChild<QQuickItem *>(u"sidebar"_s);
  const auto *pages = window->findChild<QQuickItem *>(u"pages"_s);
  QVERIFY(sidebar);
  QVERIFY(pages);
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Back, Qt::NoModifier);
  QCoreApplication::sendEvent(window, &press);
  QEvent deactivate(QEvent::WindowDeactivate);
  QCoreApplication::sendEvent(window, &deactivate);
  QVERIFY(QMetaObject::invokeMethod(sidebar, "settingsRequested"));
  QTRY_COMPARE(pages->property("depth").toInt(), 2);
  QTRY_VERIFY(!pages->property("busy").toBool());

  QVERIFY(pressBack(window));

  QTRY_COMPARE(pages->property("depth").toInt(), 1);
}

// NFR-11: after a Back at the root sent the app to the back, the first Back
// with the keyboard up gives the window only its release (measured on the
// Android 16 emulator), and Qt leaves the app if nobody takes it.
void tst_App::backKeyTakesAReleaseWhosePressItDidNotGet() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n", thursdayMorning()));
  App app(data);
  QQuickWindow *window = app.load({360, 640});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setDocumentPath(u"a.md"_s);
  QTRY_COMPARE(app.workspace().documentPath(), u"a.md"_s);

  QKeyEvent release(QEvent::KeyRelease, Qt::Key_Back, Qt::NoModifier);
  QCoreApplication::sendEvent(window, &release);

  QVERIFY(release.isAccepted());
  QCOMPARE(app.workspace().documentPath(), u"a.md"_s);
}

// NFR-11
void tst_App::backKeyClosesTheLinkPicker() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Text\n"));
  QVERIFY(data.put(*repository, u"plan.md"_s, "# Plan\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QQuickItem *text = editorOfNote(app, window, u"note.md"_s);
  QVERIFY(text);
  QTRY_COMPARE(text->property("text").toString(), u"Text\n"_s);
  QVERIFY(text->setProperty("cursorPosition", 4));
  for (const char key : {'[', '[', 'P', 'l', 'a'}) {
    QTest::keyClick(window, key);
  }
  auto *picker = window->findChild<QObject *>(u"picker"_s);
  QVERIFY(picker);
  QTRY_VERIFY(picker->property("opened").toBool());

  QVERIFY(pressBack(window));

  QTRY_VERIFY(!picker->property("opened").toBool());
  QCOMPARE(app.workspace().documentPath(), u"note.md"_s);
}

// NFR-11
void tst_App::backKeyLeavesFocusMode() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "Text\n"));
  App app(data);
  QQuickWindow *window = app.load({1280, 800});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QVERIFY(editorOfNote(app, window, u"note.md"_s));
  auto *editor = window->findChild<QQuickItem *>(u"noteEditor"_s);
  QVERIFY(editor);
  QVERIFY(editor->setProperty("focusMode", true));

  QVERIFY(pressBack(window));

  QVERIFY(!editor->property("focusMode").toBool());
  QCOMPARE(app.workspace().documentPath(), u"note.md"_s);
}

// NFR-11: as the breadcrumb.
void tst_App::backKeyGoesUpOneFolder() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Projects/Plans/a.md"_s, "# A\n"));
  App app(data);
  QQuickWindow *window = app.load({360, 640});
  QVERIFY(window);
  QVERIFY(QTest::qWaitForWindowExposed(window));
  QTRY_VERIFY(!app.workspace().repositoryId().isEmpty());
  app.workspace().setFolder(u"Projects/Plans"_s);
  QTRY_COMPARE(app.workspace().folder(), u"Projects/Plans"_s);

  QVERIFY(pressBack(window));
  QTRY_COMPARE(app.workspace().folder(), u"Projects"_s);
  QVERIFY(pressBack(window));
  QTRY_COMPARE(app.workspace().folder(), QString());

  QVERIFY(!pressBack(window));
}

QTEST_MAIN(tst_App)
#include "tst_app.moc"
