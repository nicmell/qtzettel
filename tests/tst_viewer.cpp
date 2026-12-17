#include "appconfiguration.h"
#include "appdata.h"
#include "formatregistry.h"
#include "linkrouter.h"
#include "markdownformat.h"
#include "notedocumentmodel.h"
#include "noteformats.h"
#include "notesession.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModelTester>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QList>
#include <QObject>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextFragment>
#include <QUrl>
#include <QVariant>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

// A workspace on a data folder, the rows of its open note and the router of
// their links.
class Viewer {
public:
  explicit Viewer(const AppData &data,
                  const FormatRegistry &formats = noteFormats())
      : m_workspace(data.path(), formats, thursdayMorning),
        m_configuration(data.configurationPath()) {
    m_rows.setConfiguration(&m_configuration);
    m_session.setWorkspace(&m_workspace);
    m_rows.setSession(&m_session);
    m_router.setSession(&m_session);
  }

  Workspace &workspace() { return m_workspace; }
  NoteSession &session() { return m_session; }
  NoteDocumentModel &rows() { return m_rows; }
  LinkRouter &router() { return m_router; }

  // Opens the note at `path` of the start repository, and waits for it.
  [[nodiscard]] bool open(const QString &path) {
    if (!QTest::qWaitFor(
            [this] { return !m_workspace.repositoryId().isEmpty(); })) {
      return false;
    }
    m_workspace.setDocumentPath(path);
    return QTest::qWaitFor([this, &path] { return m_session.path() == path; });
  }

  [[nodiscard]] QString textAt(int row) const {
    return m_rows.data(m_rows.index(row), NoteDocumentModel::TextRole)
        .toString();
  }

private:
  Workspace m_workspace;
  AppConfiguration m_configuration;
  NoteSession m_session;
  NoteDocumentModel m_rows;
  LinkRouter m_router;
  QAbstractItemModelTester m_tester{&m_rows};
};

// The text that the rich text engine of Qt shows for `html`.
QString shownText(const QString &html) {
  QTextDocument document;
  document.setHtml(html);
  return document.toPlainText();
}

// The href of the first link of `html`.
QString firstHref(const QString &html) {
  QTextDocument document;
  document.setHtml(html);
  for (QTextBlock block = document.begin(); block.isValid();
       block = block.next()) {
    for (auto piece = block.begin(); !piece.atEnd(); ++piece) {
      if (piece.fragment().charFormat().isAnchor()) {
        return piece.fragment().charFormat().anchorHref();
      }
    }
  }
  return {};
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

class tst_Viewer : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void tapOnTheSecondEqualTaskChangesItsLine();
  void taskTapAfterAnOutsideChangeMakesAConflictCopy();
  void twoQuickTapsMakeNoConflictCopy();
  void taskTapAfterALateReadOfTheNoteBeforeSaves();
  void taskTapDuringAReadWithMoreLinesTogglesNoOtherTask();
  void taskTapAfterAPinChangesNothing();
  void taskTapRightAfterARenameTogglesTheRenamedFile();
  void folderLinkShowsTheFolder();
  void headingOfAFailedOpenIsForgotten();
  void outsideLinkLeavesTheApp();
  void listValueShowsInAVariable();
  void contentsLeavesOutHeadingsInCode();
  void findStepsThroughAllMatches();
  void newMatchesStartAtTheFirst();
  void findMatchesNoTextAcrossAHardBreak();
  void openCountGoesUpOnceForEachOpen();
  void linkWithADotInItsNameOffersANote();
  void linkToAMissingPdfOffersNoNote();
};

void tst_Viewer::init() { QTest::failOnWarning(); }

void tst_Viewer::tapOnTheSecondEqualTaskChangesItsLine() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "- [ ] same\n- [ ] same\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));
  QCOMPARE(viewer.rows().rowCount(), 2);

  viewer.rows().toggleTask(1);

  QTRY_COMPARE(contentOf(data.filePath(*repository, u"note.md"_s)),
               "- [ ] same\n- [x] same\n"_ba);
}

void tst_Viewer::taskTapAfterAnOutsideChangeMakesAConflictCopy() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "- [ ] task\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));
  QVERIFY(
      data.put(*repository, u"note.md"_s, "- [ ] task\nFrom another app\n"));
  QSignalSpy failures(&viewer.workspace(), &Workspace::failed);

  viewer.rows().toggleTask(0);

  QTRY_COMPARE(failures.count(), 1);
  QCOMPARE(contentOf(data.filePath(*repository, u"note.md"_s)),
           "- [ ] task\nFrom another app\n"_ba);
  const QStringList copies =
      QDir(data.filePath(*repository, {}))
          .entryList({u"note (conflict*"_s}, QDir::Files);
  QCOMPARE(copies.size(), 1);
  QCOMPARE(contentOf(data.filePath(*repository, copies.constFirst())),
           "- [x] task\n"_ba);
}

void tst_Viewer::twoQuickTapsMakeNoConflictCopy() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "- [ ] a\n- [ ] b\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));
  QSignalSpy failures(&viewer.workspace(), &Workspace::failed);

  viewer.rows().toggleTask(0);
  viewer.rows().toggleTask(1);

  QTRY_COMPARE(contentOf(data.filePath(*repository, u"note.md"_s)),
               "- [x] a\n- [x] b\n"_ba);
  QCOMPARE(failures.count(), 0);
}

void tst_Viewer::taskTapAfterALateReadOfTheNoteBeforeSaves() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "- [ ] a\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "- [ ] b\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"a.md"_s));
  // The worker reads a.md again after the open of b.md.
  viewer.workspace().setMark({u"a.md"_s}, Mark::Pinned, true);
  QVERIFY(viewer.open(u"b.md"_s));
  QSignalSpy failures(&viewer.workspace(), &Workspace::failed);

  viewer.rows().toggleTask(0);

  QTRY_COMPARE(contentOf(data.filePath(*repository, u"b.md"_s)),
               "- [x] b\n"_ba);
  QCOMPARE(failures.count(), 0);
}

void tst_Viewer::taskTapDuringAReadWithMoreLinesTogglesNoOtherTask() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s,
                   "- [ ] a\n- [ ] b\n- [ ] c\n- [ ] d\n- [ ] e\n- [ ] f\n"
                   "- [ ] g\n- [ ] h\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));
  QSignalSpy failures(&viewer.workspace(), &Workspace::failed);
  // The pin adds frontmatter lines before the tasks, and the pane shows the
  // note before the pin.
  viewer.workspace().setMark({u"note.md"_s}, Mark::Pinned, true);

  viewer.rows().toggleTask(7);

  QTRY_COMPARE(failures.count(), 1);
  const QByteArray text = contentOf(data.filePath(*repository, u"note.md"_s));
  QVERIFY(text.contains("pin: true"));
  QVERIFY(!text.contains("[x]"));
}

void tst_Viewer::taskTapAfterAPinChangesNothing() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "- [ ] task\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));
  QSignalSpy failures(&viewer.workspace(), &Workspace::failed);
  // The pane shows the note before the pin when the tap comes.
  viewer.workspace().setMark({u"note.md"_s}, Mark::Pinned, true);

  viewer.rows().toggleTask(0);

  QTRY_COMPARE(failures.count(), 1);
  const QByteArray text = contentOf(data.filePath(*repository, u"note.md"_s));
  QVERIFY(text.contains("pin: true"));
  QVERIFY(!text.contains("[x]"));
  QCOMPARE(QDir(data.filePath(*repository, {}))
               .entryList({u"note (conflict*"_s}, QDir::Files),
           QStringList());
}

void tst_Viewer::taskTapRightAfterARenameTogglesTheRenamedFile() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "- [ ] task\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));
  const QObject receiver;
  bool tapped = false;
  // The tap comes after the signal of the rename, before the end of the read
  // of the renamed note.
  QObject::connect(&viewer.workspace(), &Workspace::documentChanged, &receiver,
                   [&viewer, &tapped] {
                     if (!tapped &&
                         viewer.workspace().documentPath() == u"renamed.md"_s) {
                       tapped = true;
                       viewer.rows().toggleTask(0);
                     }
                   });

  viewer.workspace().rename({.path = u"note.md"_s, .newName = u"renamed"_s});

  QTRY_VERIFY(tapped);
  QTRY_COMPARE(contentOf(data.filePath(*repository, u"renamed.md"_s)),
               "- [x] task\n"_ba);
}

void tst_Viewer::folderLinkShowsTheFolder() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Projects/plan.md"_s, "# Plan\n"));
  QVERIFY(data.put(*repository, u"note.md"_s, "[[Projects/]]\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));

  viewer.router().activate(firstHref(viewer.textAt(0)));

  QTRY_COMPARE(viewer.workspace().folder(), u"Projects"_s);
}

void tst_Viewer::headingOfAFailedOpenIsForgotten() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "[[b#Later]]\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n## Later\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"a.md"_s));
  QVERIFY(QFile::remove(data.filePath(*repository, u"b.md"_s)));
  QSignalSpy failures(&viewer.workspace(), &Workspace::failed);
  QSignalSpy headings(&viewer.router(), &LinkRouter::headingRequested);
  viewer.router().activate(firstHref(viewer.textAt(0)));
  QTRY_COMPARE(failures.count(), 1);
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n## Later\n"));

  QVERIFY(viewer.open(u"b.md"_s));

  QCoreApplication::processEvents();
  QCOMPARE(headings.count(), 0);
}

void tst_Viewer::outsideLinkLeavesTheApp() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s,
                   "[site](https://example.com/page)\n"));
  UrlCatcher catcher;
  QDesktopServices::setUrlHandler(u"https"_s, &catcher, "open");
  const auto unset =
      qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"https"_s); });
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));

  viewer.router().activate(firstHref(viewer.textAt(0)));

  QTRY_COMPARE(catcher.urls(),
               QList<QUrl>{QUrl(u"https://example.com/page"_s)});
  QCOMPARE(viewer.workspace().documentPath(), u"note.md"_s);
}

void tst_Viewer::listValueShowsInAVariable() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s,
                   "---\ntags: [a, b]\n---\n${tags}$\n"));
  Viewer viewer(data);

  QVERIFY(viewer.open(u"note.md"_s));

  QCOMPARE(viewer.rows().rowCount(), 1);
  QCOMPARE(shownText(viewer.textAt(0)), u"a, b"_s);
}

void tst_Viewer::contentsLeavesOutHeadingsInCode() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s,
                   "[TOC]\n\n# One\n\n```\n# Not a heading\n```\n\n## Two\n"));
  Viewer viewer(data);

  QVERIFY(viewer.open(u"note.md"_s));

  QCOMPARE(shownText(viewer.textAt(0)), u"One\nTwo"_s);
}

void tst_Viewer::findStepsThroughAllMatches() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "alpha beta alpha\n\nalpha\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));
  viewer.rows().setFindText(u"alpha"_s);
  QCOMPARE(viewer.rows().matchCount(), 3);

  constexpr int steps = 3;
  QList<int> matches;
  matches.reserve(steps);
  QList<int> rows;
  rows.reserve(steps);
  for (int step = 0; step < steps; ++step) {
    viewer.rows().findNext();
    matches.append(viewer.rows().currentMatch());
    rows.append(viewer.rows().currentMatchRow());
  }

  QCOMPARE(matches, (QList<int>{1, 2, 0}));
  QCOMPARE(rows, (QList<int>{0, 1, 0}));
}

void tst_Viewer::newMatchesStartAtTheFirst() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"hidden.md"_s, "||alpha||\n"));
  QVERIFY(data.put(*repository, u"shown.md"_s, "alpha alpha\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"hidden.md"_s));
  viewer.rows().setFindText(u"alpha"_s);
  QCOMPARE(viewer.rows().matchCount(), 0);

  QVERIFY(viewer.open(u"shown.md"_s));

  QCOMPARE(viewer.rows().matchCount(), 2);
  QCOMPARE(viewer.rows().currentMatch(), 0);
  QVERIFY(viewer.open(u"hidden.md"_s));
  QCOMPARE(viewer.rows().matchCount(), 0);

  viewer.rows().showSpoiler(0);

  QCOMPARE(viewer.rows().matchCount(), 1);
  QCOMPARE(viewer.rows().currentMatch(), 0);
}

void tst_Viewer::findMatchesNoTextAcrossAHardBreak() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "foo\\\nbar\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));

  viewer.rows().setFindText(u"foobar"_s);

  QCOMPARE(viewer.rows().matchCount(), 0);
}

void tst_Viewer::openCountGoesUpOnceForEachOpen() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "${accessed}$\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"a.md"_s));
  QCOMPARE(shownText(viewer.textAt(0)), u"1"_s);
  QSignalSpy renders(&viewer.session(), &NoteSession::noteChanged);

  viewer.workspace().refresh();

  QTRY_COMPARE_GE(renders.count(), 1);
  QCOMPARE(shownText(viewer.textAt(0)), u"1"_s);
  QVERIFY(viewer.open(u"b.md"_s));
  QVERIFY(viewer.open(u"a.md"_s));
  QCOMPARE(shownText(viewer.textAt(0)), u"2"_s);
}

void tst_Viewer::linkWithADotInItsNameOffersANote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "[[Meeting 3.5]]\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));
  QSignalSpy offers(&viewer.router(), &LinkRouter::noteOffered);

  viewer.router().activate(firstHref(viewer.textAt(0)));

  QCOMPARE(offers.count(), 1);
  QCOMPARE(offers.at(0).at(0).toString(), u"Meeting 3.5"_s);
}

void tst_Viewer::linkToAMissingPdfOffersNoNote() {
  FormatRegistry formats;
  QVERIFY(formats.add(std::make_unique<MarkdownFormat>()));
  QVERIFY(formats.add(
      std::make_unique<TestFormat>(u"pdf"_s, QStringList{u"pdf"_s})));
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "[the paper](file.pdf)\n"));
  Viewer viewer(data, formats);
  QVERIFY(viewer.open(u"note.md"_s));
  QSignalSpy offers(&viewer.router(), &LinkRouter::noteOffered);
  QSignalSpy failures(&viewer.router(), &LinkRouter::failed);

  viewer.router().activate(firstHref(viewer.textAt(0)));

  QCOMPARE(offers.count(), 0);
  QCOMPARE(failures.count(), 1);
}

QTEST_MAIN(tst_Viewer)
#include "tst_viewer.moc"
