#include "appconfiguration.h"
#include "appdata.h"
#include "formatregistry.h"
#include "formats.h"
#include "formatviews.h"
#include "noteformats.h"
#include "searchcontroller.h"
#include "searchresultmodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModelTester>
#include <QObject>
#include <QStringList>
#include <QTest>
#include <QUuid>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// The paths of the results, in the order of their names.
QStringList pathsOf(const SearchResultModel &results) {
  QStringList paths = columnOf(results, SearchResultModel::PathRole);
  std::ranges::sort(paths);
  return paths;
}

// A search on the repository "Notes" of a data folder.
class Session {
public:
  explicit Session(const AppData &data,
                   const FormatRegistry &formats = noteFormats())
      : m_workspace(data.path(), formats, thursdayMorning),
        m_configuration(data.configurationPath()) {
    m_search.setConfiguration(&m_configuration);
    m_search.setWorkspace(&m_workspace);
  }

  [[nodiscard]] bool isOpen() {
    return QTest::qWaitFor(
        [this] { return !m_workspace.repositoryId().isEmpty(); });
  }
  Workspace &workspace() { return m_workspace; }
  SearchController &search() { return m_search; }
  SearchResultModel &results() { return *m_search.results(); }

private:
  Workspace m_workspace;
  AppConfiguration m_configuration;
  SearchController m_search;
};

} // namespace

class tst_SearchController : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void secondTagNarrowsTheResults();
  void removedChipWidensTheResults();
  void currentFolderChipLimitsTheResults();
  void snippetTextIsEscaped();
  void oldAnswerIsDropped();
  void searchWithNoTermStaysIdle();
  void folderOrRepositoryChangeClosesTheSearch();
  void searchFindsACellOfATable();
};

void tst_SearchController::secondTagNarrowsTheResults() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\n#one\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n#one #two\n"));
  QVERIFY(data.put(*repository, u"c.md"_s, "# C\n\n#two\n"));
  Session session(data);
  QVERIFY(session.isOpen());
  const QAbstractItemModelTester tester(&session.results());
  session.workspace().requestSearch(
      {.attribute = u"tags"_s, .value = u"one"_s});
  QTRY_COMPARE(pathsOf(session.results()), (QStringList{u"a.md"_s, u"b.md"_s}));

  session.workspace().requestSearch(
      {.attribute = u"tags"_s, .value = u"two"_s});

  QTRY_COMPARE(pathsOf(session.results()), QStringList{u"b.md"_s});
  QCOMPARE(session.search().tags(), (QStringList{u"one"_s, u"two"_s}));
}

void tst_SearchController::removedChipWidensTheResults() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\n#one\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n#one #two\n"));
  Session session(data);
  QVERIFY(session.isOpen());
  session.workspace().requestSearch(
      {.attribute = u"tags"_s, .value = u"one"_s});
  QTRY_COMPARE(session.results().count(), 2);
  session.workspace().requestSearch(
      {.attribute = u"tags"_s, .value = u"two"_s});
  QTRY_COMPARE(pathsOf(session.results()), QStringList{u"b.md"_s});

  session.search().removeTag(u"two"_s);

  QTRY_COMPARE(pathsOf(session.results()), (QStringList{u"a.md"_s, u"b.md"_s}));
}

void tst_SearchController::currentFolderChipLimitsTheResults() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Sub/a.md"_s, "alpha\n"));
  QVERIFY(data.put(*repository, u"Sub/Inner/b.md"_s, "alpha\n"));
  QVERIFY(data.put(*repository, u"Other/c.md"_s, "alpha\n"));
  QVERIFY(data.put(*repository, u"d.md"_s, "alpha\n"));
  Session session(data);
  QVERIFY(session.isOpen());
  session.workspace().setFolder(u"Sub"_s);
  session.search().setText(u"alpha"_s);
  session.search().start();
  QTRY_COMPARE(session.results().count(), 4);

  session.search().setCurrentFolder(true);

  QTRY_COMPARE(pathsOf(session.results()),
               (QStringList{u"Sub/Inner/b.md"_s, u"Sub/a.md"_s}));
}

void tst_SearchController::snippetTextIsEscaped() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "Write `<b>` for bold, alpha\n"));
  Session session(data);
  QVERIFY(session.isOpen());

  session.search().setText(u"alpha"_s);
  session.search().start();

  QTRY_COMPARE(session.results().count(), 1);
  QCOMPARE(columnOf(session.results(), SearchResultModel::SnippetRole),
           QStringList{u"Write &lt;b&gt; for bold, <b>alpha</b>"_s});
}

void tst_SearchController::oldAnswerIsDropped() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "alpha\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "beta\n"));
  Session session(data);
  QVERIFY(session.isOpen());
  QStringList shown;
  connect(&session.results(), &SearchResultModel::modelReset, this,
          [&session, &shown] { shown += pathsOf(session.results()); });

  session.search().setText(u"alpha"_s);
  session.search().start();
  session.search().setText(u"beta"_s);
  session.search().start();

  QTRY_COMPARE(pathsOf(session.results()), QStringList{u"b.md"_s});
  QVERIFY2(!shown.contains(u"a.md"_s), qPrintable(shown.join(u", "_s)));
}

// A search with no text and no chip showed the error "The search has no term
// to look for".
void tst_SearchController::searchWithNoTermStaysIdle() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "alpha\n"));
  Session session(data);
  QVERIFY(session.isOpen());
  session.search().setText(u"  "_s);

  session.search().start();

  // The worker runs its tasks in order: a search answers before this one.
  const auto later = session.workspace().binItems();
  QTRY_VERIFY(later.isFinished());
  QCoreApplication::processEvents();
  QCOMPARE(session.results().state(), SearchResultModel::State::Idle);
}

void tst_SearchController::folderOrRepositoryChangeClosesTheSearch() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const auto other = data.addRepository(u"Other"_s);
  QVERIFY2(other, errorOf(other).constData());
  QVERIFY(data.put(*repository, u"Sub/a.md"_s, "alpha\n"));
  QVERIFY(data.put(*other, u"b.md"_s, "alpha\n"));
  Session session(data);
  QVERIFY(session.isOpen());
  session.workspace().setRepositoryId(
      repository->id.toString(QUuid::WithoutBraces));
  QTRY_COMPARE(session.workspace().repositoryTitle(), u"Notes"_s);
  session.search().setText(u"alpha"_s);
  session.search().start();
  QTRY_COMPARE(session.results().count(), 1);

  session.workspace().setFolder(u"Sub"_s);

  QVERIFY(!session.search().isActive());
  QCOMPARE(session.results().state(), SearchResultModel::State::Idle);

  session.search().setText(u"alpha"_s);
  session.search().start();
  QTRY_COMPARE(session.results().count(), 1);

  session.workspace().setRepositoryId(other->id.toString(QUuid::WithoutBraces));

  QTRY_COMPARE(session.workspace().repositoryTitle(), u"Other"_s);
  QVERIFY(!session.search().isActive());
}

void tst_SearchController::searchFindsACellOfATable() {
#ifndef QTZETTEL_FORMAT_CSV
  QSKIP("The build has no format for CSV files");
#endif
  FormatRegistry formats;
  FormatViews views;
  const auto added = addFormats(formats, views);
  QVERIFY2(added, errorOf(added).constData());
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\nNo street here\n"));
  QVERIFY(
      data.put(*repository, u"data.csv"_s, "name,street\nAda,Lovelace Lane\n"));
  Session session(data, formats);
  QVERIFY(session.isOpen());

  session.search().setText(u"lovelace"_s);
  session.search().start();

  QTRY_COMPARE(pathsOf(session.results()), QStringList{u"data.csv"_s});
}

QTEST_MAIN(tst_SearchController)
#include "tst_searchcontroller.moc"
