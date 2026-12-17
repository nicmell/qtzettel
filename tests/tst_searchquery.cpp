#include "documentindex.h"
#include "filestore.h"
#include "indexfixture.h"
#include "searchquery.h"
#include "testhelpers.h"
#include "textfile.h"

#include <QTest>

#include <variant>

using namespace Qt::StringLiterals;

namespace {

// Three notes: a.md with alpha, ab.md with alpha and beta, b.md with beta.
std::expected<DocumentIndex, QString>
alphaAndBeta(const IndexFixture &fixture) {
  if (!fixture.isValid() || !fixture.put(u"a.md"_s, "The alpha test\n") ||
      !fixture.put(u"ab.md"_s, "An alpha and a beta\n") ||
      !fixture.put(u"b.md"_s, "The beta test\n")) {
    return std::unexpected(u"Could not write the notes"_s);
  }
  return fixture.scannedIndex();
}

// The paths of the notes that `text` finds in `folder`, by file name.
std::expected<QStringList, QString> found(const DocumentIndex &index,
                                          QStringView text,
                                          const QString &folder = {}) {
  const auto query = SearchQuery::parse(text);
  if (!query) {
    return std::unexpected(query.error());
  }
  const auto results = index.search(
      *query, folder,
      {.key = SortKey::FileName, .direction = Qt::AscendingOrder}, {});
  if (!results) {
    return std::unexpected(results.error());
  }
  QStringList paths;
  paths.reserve(results->size());
  for (const SearchResult &result : *results) {
    paths.append(result.document.path);
  }
  return paths;
}

} // namespace

class tst_SearchQuery : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void twoWordsMustBothMatch();
  void orFindsEitherWord();
  void excludedTermIsLeftOut();
  void excludedTermAloneIsAnError();
  void prefixFindsTheWordStart();
  void tagQueryIsNotSplit();
  void tagQueryFindsTheTagsBelow();
  void stemFindsCloseVariants();
  void queryWithoutAccentsFindsTheAccentedWord();
  void folderLimitLeavesOutOtherFolders();
  void quoteInATermDoesNotBreakTheQuery();
  void indexFindsTheTextRightAfterASave();
  void snippetMarksTheMatchedWord();
  void snippetsGoToTheFirstRowsOfTheOrder();
  void prefixFindsAWordLongerThanItsStem_data();
  void prefixFindsAWordLongerThanItsStem();
  void orJoinsOnlyTwoSearchedTerms_data();
  void orJoinsOnlyTwoSearchedTerms();
};

void tst_SearchQuery::init() { QTest::failOnWarning(); }

void tst_SearchQuery::twoWordsMustBothMatch() {
  const IndexFixture fixture;
  const auto index = alphaAndBeta(fixture);
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"alpha beta");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"ab.md"_s});
}

void tst_SearchQuery::orFindsEitherWord() {
  const IndexFixture fixture;
  const auto index = alphaAndBeta(fixture);
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"alpha OR beta");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, (QStringList{u"a.md"_s, u"ab.md"_s, u"b.md"_s}));
}

void tst_SearchQuery::excludedTermIsLeftOut() {
  const IndexFixture fixture;
  const auto index = alphaAndBeta(fixture);
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"alpha -beta");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::excludedTermAloneIsAnError() {
  QVERIFY(!SearchQuery::parse(u"-beta"));
  QVERIFY(!SearchQuery::parse(u"-beta alpha"));
  QVERIFY(SearchQuery::parse(u"alpha -beta"));
}

void tst_SearchQuery::prefixFindsTheWordStart() {
  const IndexFixture fixture;
  const auto index = alphaAndBeta(fixture);
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"alph*");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, (QStringList{u"a.md"_s, u"ab.md"_s}));
}

void tst_SearchQuery::tagQueryIsNotSplit() {
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  QVERIFY(fixture.put(u"tag.md"_s, "Trip #travel/italy\n"));
  QVERIFY(fixture.put(u"words.md"_s, "Travel Italy at last\n"));
  const auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"#travel/italy");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"tag.md"_s});
}

void tst_SearchQuery::tagQueryFindsTheTagsBelow() {
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  QVERIFY(fixture.put(u"italy.md"_s, "#travel/italy\n"));
  QVERIFY(fixture.put(u"travel.md"_s, "#Travel\n"));
  QVERIFY(fixture.put(u"travels.md"_s, "#travels\n"));
  const auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"#travel");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, (QStringList{u"italy.md"_s, u"travel.md"_s}));
}

void tst_SearchQuery::stemFindsCloseVariants() {
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  QVERIFY(fixture.put(u"a.md"_s, "One note\n"));
  const auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"notes");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::queryWithoutAccentsFindsTheAccentedWord() {
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  QVERIFY(fixture.put(u"a.md"_s, u"Un caf\u00e9\n"_s.toUtf8()));
  const auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"cafe");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::folderLimitLeavesOutOtherFolders() {
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  for (const QString &path :
       {u"Plans/a.md"_s, u"Plans/2026/b.md"_s, u"Plansx/c.md"_s, u"d.md"_s}) {
    QVERIFY(fixture.put(path, "alpha\n"));
  }
  const auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"alpha", u"Plans"_s);

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, (QStringList{u"Plans/a.md"_s, u"Plans/2026/b.md"_s}));
}

void tst_SearchQuery::quoteInATermDoesNotBreakTheQuery() {
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  QVERIFY(fixture.put(u"a.md"_s, "They say \"hello\" twice\n"));
  const auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"say\"hello");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::indexFindsTheTextRightAfterASave() {
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  QVERIFY(fixture.put(u"a.md"_s, "First text\n"));
  auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());
  FileStore store = fixture.store();
  const auto note = store.read(u"a.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  const auto saved = store.save(
      u"a.md"_s, encodeText(u"A zebra\n"_s, TextFile{}).value_or(QByteArray()),
      note->stamp);
  QVERIFY2(saved, errorOf(saved).constData());
  QVERIFY(std::holds_alternative<FileStamp>(*saved));

  const auto updated = index->updateDocument(u"a.md"_s);

  QVERIFY2(updated, errorOf(updated).constData());
  const auto paths = found(*index, u"zebra");
  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::snippetMarksTheMatchedWord() {
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  QVERIFY(fixture.put(u"a.md"_s, "The alpha test\n"));
  const auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto query = SearchQuery::parse(u"alpha");
  QVERIFY2(query, errorOf(query).constData());

  const auto results = index->search(*query, {}, {}, {});

  QVERIFY2(results, errorOf(results).constData());
  QCOMPARE(results->value(0).snippet, u"The "_s + snippetMatchStart +
                                          u"alpha"_s + snippetMatchEnd +
                                          u" test"_s);
}

void tst_SearchQuery::snippetsGoToTheFirstRowsOfTheOrder() {
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  for (qsizetype note = 0; note <= searchSnippetRows; ++note) {
    QVERIFY(fixture.put(u"%1.md"_s.arg(note, 4, 10, u'0'), "The alpha test\n"));
  }
  const auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto query = SearchQuery::parse(u"alpha");
  QVERIFY2(query, errorOf(query).constData());

  // The reverse of the order of the paths.
  const auto results = index->search(
      *query, {}, {.key = SortKey::FileName, .direction = Qt::DescendingOrder},
      {});

  QVERIFY2(results, errorOf(results).constData());
  QCOMPARE(results->size(), searchSnippetRows + 1);
  QCOMPARE(results->constFirst().document.path,
           u"%1.md"_s.arg(searchSnippetRows, 4, 10, u'0'));
  QVERIFY(!results->constFirst().snippet.isEmpty());
  QVERIFY(!results->at(searchSnippetRows - 1).snippet.isEmpty());
  QVERIFY(results->constLast().snippet.isEmpty());
}

void tst_SearchQuery::prefixFindsAWordLongerThanItsStem_data() {
  QTest::addColumn<QString>("query");
  QTest::newRow("organization") << u"organiz*"_s;
  QTest::newRow("meeting") << u"meeti*"_s;
  QTest::newRow("running") << u"runn*"_s;
}

void tst_SearchQuery::prefixFindsAWordLongerThanItsStem() {
  QFETCH(QString, query);
  const IndexFixture fixture;
  QVERIFY(fixture.isValid());
  QVERIFY(fixture.put(u"a.md"_s, "An organization meeting about running\n"));
  const auto index = fixture.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, query);

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::orJoinsOnlyTwoSearchedTerms_data() {
  QTest::addColumn<QString>("query");
  QTest::addColumn<QStringList>("paths");
  QTest::newRow("after an excluded term")
      << u"x -draft & OR idea"_s << QStringList{u"x-idea.md"_s};
  QTest::newRow("after a word with nothing to search")
      << u"alpha & OR beta"_s << QStringList{u"ab.md"_s};
  QTest::newRow("before an excluded term")
      << u"alpha OR -beta"_s << QStringList{u"a.md"_s};
}

void tst_SearchQuery::orJoinsOnlyTwoSearchedTerms() {
  QFETCH(QString, query);
  QFETCH(QStringList, paths);
  const IndexFixture fixture;
  QVERIFY(fixture.put(u"x-idea.md"_s, "x and an idea\n"));
  QVERIFY(fixture.put(u"x-draft.md"_s, "x and a draft\n"));
  const auto index = alphaAndBeta(fixture);
  QVERIFY2(index, errorOf(index).constData());

  const auto result = found(*index, query);

  QVERIFY2(result, errorOf(result).constData());
  QCOMPARE(*result, paths);
}

QTEST_GUILESS_MAIN(tst_SearchQuery)
#include "tst_searchquery.moc"
