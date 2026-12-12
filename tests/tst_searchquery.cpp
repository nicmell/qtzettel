#include "apppaths.h"
#include "noteindex.h"
#include "notestore.h"
#include "repository.h"
#include "searchquery.h"
#include "testhelpers.h"

#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

#include <utility>
#include <variant>

using namespace Qt::StringLiterals;

namespace {

// A repository in a data folder, with its index.
class SearchedRepository {
public:
  [[nodiscard]] bool isValid() const { return m_data.isValid(); }

  [[nodiscard]] bool put(const QString &path, QByteArrayView text) const {
    const QString file =
        m_data.filePath(AppPaths::repository(m_repository.id) + u'/' + path);
    return QDir().mkpath(QFileInfo(file).absolutePath()) &&
           writeFile(file, text);
  }

  [[nodiscard]] std::expected<NoteIndex, QString> scannedIndex() const {
    auto opened = NoteIndex::open(AppPaths(m_data.path()), m_repository);
    if (!opened) {
      return std::unexpected(opened.error());
    }
    NoteIndex index = std::move(*opened);
    if (const auto scanned = index.scan(); !scanned) {
      return std::unexpected(scanned.error());
    }
    return index;
  }

  [[nodiscard]] NoteStore store() const {
    return {QUrl::fromLocalFile(
                m_data.filePath(AppPaths::repository(m_repository.id))),
            m_repository.properties, [] { return thursdayMorning(); }};
  }

private:
  QTemporaryDir m_data;
  Repository m_repository{.id = QUuid::createUuid(),
                          .title = u"Notes"_s,
                          .hidden = false,
                          .properties = {}};
};

// The paths of the notes that `text` finds in `folder`, by file name.
std::expected<QStringList, QString>
found(const NoteIndex &index, QStringView text, const QString &folder = {}) {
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
    paths.append(result.note.path);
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

private:
  // Three notes: a.md with alpha, ab.md with alpha and beta, b.md with beta.
  std::optional<NoteIndex> alphaAndBeta();

  std::optional<SearchedRepository> m_repository;
};

void tst_SearchQuery::init() {
  QTest::failOnWarning();
  m_repository.emplace();
}

std::optional<NoteIndex> tst_SearchQuery::alphaAndBeta() {
  if (!m_repository->isValid() ||
      !m_repository->put(u"a.md"_s, "The alpha test\n") ||
      !m_repository->put(u"ab.md"_s, "An alpha and a beta\n") ||
      !m_repository->put(u"b.md"_s, "The beta test\n")) {
    return std::nullopt;
  }
  auto index = m_repository->scannedIndex();
  if (!index) {
    return std::nullopt;
  }
  return std::move(*index);
}

void tst_SearchQuery::twoWordsMustBothMatch() {
  const std::optional<NoteIndex> index = alphaAndBeta();
  QVERIFY(index);

  const auto paths = found(*index, u"alpha beta");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"ab.md"_s});
}

void tst_SearchQuery::orFindsEitherWord() {
  const std::optional<NoteIndex> index = alphaAndBeta();
  QVERIFY(index);

  const auto paths = found(*index, u"alpha OR beta");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, (QStringList{u"a.md"_s, u"ab.md"_s, u"b.md"_s}));
}

void tst_SearchQuery::excludedTermIsLeftOut() {
  const std::optional<NoteIndex> index = alphaAndBeta();
  QVERIFY(index);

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
  const std::optional<NoteIndex> index = alphaAndBeta();
  QVERIFY(index);

  const auto paths = found(*index, u"alph*");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, (QStringList{u"a.md"_s, u"ab.md"_s}));
}

void tst_SearchQuery::tagQueryIsNotSplit() {
  QVERIFY(m_repository->isValid());
  QVERIFY(m_repository->put(u"tag.md"_s, "Trip #travel/italy\n"));
  QVERIFY(m_repository->put(u"words.md"_s, "Travel Italy at last\n"));
  const auto index = m_repository->scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"#travel/italy");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"tag.md"_s});
}

void tst_SearchQuery::tagQueryFindsTheTagsBelow() {
  QVERIFY(m_repository->isValid());
  QVERIFY(m_repository->put(u"italy.md"_s, "#travel/italy\n"));
  QVERIFY(m_repository->put(u"travel.md"_s, "#Travel\n"));
  QVERIFY(m_repository->put(u"travels.md"_s, "#travels\n"));
  const auto index = m_repository->scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"#travel");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, (QStringList{u"italy.md"_s, u"travel.md"_s}));
}

void tst_SearchQuery::stemFindsCloseVariants() {
  QVERIFY(m_repository->isValid());
  QVERIFY(m_repository->put(u"a.md"_s, "One note\n"));
  const auto index = m_repository->scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"notes");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::queryWithoutAccentsFindsTheAccentedWord() {
  QVERIFY(m_repository->isValid());
  QVERIFY(m_repository->put(u"a.md"_s, u"Un café\n"_s.toUtf8()));
  const auto index = m_repository->scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"cafe");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::folderLimitLeavesOutOtherFolders() {
  QVERIFY(m_repository->isValid());
  for (const QString &path :
       {u"Plans/a.md"_s, u"Plans/2026/b.md"_s, u"Plansx/c.md"_s, u"d.md"_s}) {
    QVERIFY(m_repository->put(path, "alpha\n"));
  }
  const auto index = m_repository->scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"alpha", u"Plans"_s);

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, (QStringList{u"Plans/a.md"_s, u"Plans/2026/b.md"_s}));
}

void tst_SearchQuery::quoteInATermDoesNotBreakTheQuery() {
  QVERIFY(m_repository->isValid());
  QVERIFY(m_repository->put(u"a.md"_s, "They say \"hello\" twice\n"));
  const auto index = m_repository->scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto paths = found(*index, u"say\"hello");

  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::indexFindsTheTextRightAfterASave() {
  QVERIFY(m_repository->isValid());
  QVERIFY(m_repository->put(u"a.md"_s, "First text\n"));
  auto index = m_repository->scannedIndex();
  QVERIFY2(index, errorOf(index).constData());
  NoteStore store = m_repository->store();
  const auto note = store.read(u"a.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  const auto saved = store.save(u"a.md"_s, u"A zebra\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QVERIFY(std::holds_alternative<NoteStamp>(*saved));

  const auto updated = index->updateNote(u"a.md"_s);

  QVERIFY2(updated, errorOf(updated).constData());
  const auto paths = found(*index, u"zebra");
  QVERIFY2(paths, errorOf(paths).constData());
  QCOMPARE(*paths, QStringList{u"a.md"_s});
}

void tst_SearchQuery::snippetMarksTheMatchedWord() {
  QVERIFY(m_repository->isValid());
  QVERIFY(m_repository->put(u"a.md"_s, "The alpha test\n"));
  const auto index = m_repository->scannedIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto query = SearchQuery::parse(u"alpha");
  QVERIFY2(query, errorOf(query).constData());

  const auto results = index->search(*query, {}, {}, {});

  QVERIFY2(results, errorOf(results).constData());
  QCOMPARE(results->value(0).snippet, u"The "_s + snippetMatchStart +
                                          u"alpha"_s + snippetMatchEnd +
                                          u" test"_s);
}

QTEST_GUILESS_MAIN(tst_SearchQuery)
#include "tst_searchquery.moc"
