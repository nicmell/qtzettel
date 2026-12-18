#include "documentfacts.h"
#include "documentformat.h"
#include "documentindex.h"
#include "formatregistry.h"
#include "indexfixture.h"
#include "localstate.h"
#include "markdownformat.h"
#include "noteformats.h"
#include "sqlconnection.h"
#include "testhelpers.h"

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QList>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QTest>
#include <QTime>

#include <array>
#include <memory>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

QDateTime dayOf2026(int day) { return {QDate(2026, 1, day), QTime(12, 0)}; }

// The SQL of the index of version 1, whose schema had the version 3.
constexpr auto version3Schema = std::to_array<QStringView>({
    u"CREATE TABLE IF NOT EXISTS notes (id INTEGER PRIMARY KEY, path TEXT NOT "
    u"NULL UNIQUE, folder TEXT NOT NULL, file_name TEXT NOT NULL, title TEXT "
    u"NOT NULL, note_id TEXT NOT NULL, created INTEGER NOT NULL, modified "
    u"INTEGER NOT NULL, size INTEGER NOT NULL, words INTEGER NOT NULL, "
    u"characters INTEGER NOT NULL, preview TEXT NOT NULL, pinned INTEGER NOT "
    u"NULL, bookmarked INTEGER NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS notes_by_folder ON notes (folder)",
    u"CREATE INDEX IF NOT EXISTS notes_by_note_id ON notes (note_id)",
    u"CREATE TABLE IF NOT EXISTS tags (note INTEGER NOT NULL, tag TEXT NOT "
    u"NULL)",
    u"CREATE INDEX IF NOT EXISTS tags_by_note ON tags (note)",
    u"CREATE INDEX IF NOT EXISTS tags_by_tag ON tags (tag)",
    u"CREATE TABLE IF NOT EXISTS tag_names (tag TEXT PRIMARY KEY, display TEXT "
    u"NOT NULL)",
    u"CREATE TABLE IF NOT EXISTS authors (note INTEGER NOT NULL, author TEXT "
    u"NOT NULL, display TEXT NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS authors_by_note ON authors (note)",
    u"CREATE INDEX IF NOT EXISTS authors_by_author ON authors (author)",
    u"CREATE TABLE IF NOT EXISTS attributes (note INTEGER NOT NULL, key TEXT "
    u"NOT NULL, value TEXT NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS attributes_by_note ON attributes (note)",
    u"CREATE INDEX IF NOT EXISTS attributes_by_key ON attributes (key)",
    u"CREATE TABLE IF NOT EXISTS links (source INTEGER NOT NULL, target TEXT "
    u"NOT NULL, heading TEXT NOT NULL DEFAULT '', resolved INTEGER)",
    u"CREATE INDEX IF NOT EXISTS links_by_source ON links (source)",
    u"CREATE INDEX IF NOT EXISTS links_by_resolved ON links (resolved)",
    u"CREATE TABLE IF NOT EXISTS headings (note INTEGER NOT NULL, position "
    u"INTEGER NOT NULL, level INTEGER NOT NULL, text TEXT NOT NULL, slug TEXT "
    u"NOT NULL, line INTEGER NOT NULL)",
    u"CREATE INDEX IF NOT EXISTS headings_by_note ON headings (note)",
    u"CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value TEXT "
    u"NOT NULL)",
    u"CREATE VIRTUAL TABLE IF NOT EXISTS notes_fts USING fts5 (title, body, "
    u"tokenize = 'porter unicode61 remove_diacritics 2')",
    u"CREATE VIRTUAL TABLE IF NOT EXISTS words_fts USING fts5 (title, body, "
    u"content = '', contentless_delete = 1, tokenize = 'unicode61 "
    u"remove_diacritics 2')",
});

// A format of these tests, with a facts limit of 10 bytes.
struct CountingSpec {
  QString id;
  QString extension;
  // What factsVersion() gives.
  QByteArray version;
  // Counts the calls of readFacts().
  int *reads = nullptr;
};

// Its facts hold its ID as title.
class CountingFormat final : public DocumentFormat {
public:
  explicit CountingFormat(CountingSpec spec) : m_spec(std::move(spec)) {}

  [[nodiscard]] QString id() const override { return m_spec.id; }
  [[nodiscard]] QStringList extensions() const override {
    return {m_spec.extension};
  }
  [[nodiscard]] qint64 factsLimit() const override { return 10; }
  [[nodiscard]] QByteArray factsVersion(const FactsContext &) const override {
    return m_spec.version;
  }
  [[nodiscard]] DocumentFacts readFacts(const FactsSource &,
                                        const FactsContext &) const override {
    ++*m_spec.reads;
    DocumentFacts facts;
    facts.title = m_spec.id;
    return facts;
  }

private:
  CountingSpec m_spec;
};

FormatRegistry registryOf(const QList<CountingSpec> &specs) {
  FormatRegistry registry;
  for (const CountingSpec &spec : specs) {
    // The tests give each format its own ID and extension: nothing refuses it.
    std::ignore = registry.add(std::make_unique<CountingFormat>(spec));
  }
  return registry;
}

// Scans the files of `data` with `formats` in an index that closes after it.
std::expected<void, QString> scanWith(const IndexFixture &data,
                                      const FormatRegistry &formats) {
  auto index = data.openIndex(formats);
  if (!index) {
    return std::unexpected(index.error());
  }
  const auto scanned = index->scan();
  if (!scanned) {
    return std::unexpected(scanned.error());
  }
  return {};
}

} // namespace

class tst_DocumentIndex : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void deletedDatabaseIsBuiltAgain();
  void tagsThatDifferInCaseOrFormAreOneTag();
  void tagShowsInItsFirstForm();
  void excludedFileHasNoRows();
  void failedConfigurationLoadKeepsTheIndex();
  void outsideChangeUpdatesTheTitle();
  void deletedFileLeavesTheIndex();
  void openCountsSurviveARebuild();
  void noteOpenedLastComesFirstInTheRecentNotes();
  void pinnedNotesComeFirstInEachSort();
  void accentedTitleSortsWithItsLetter();
  void configurationChangeRereadsEachNote();
  void corruptIndexIsBuiltAgain();
  void indexWithABrokenBodyIsBuiltAgain();
  void unreadableNoteDoesNotStopTheScan();
  void scanSkipsASymbolicLinkToAFolder();
  void renameMovesTheStateOfTheNote_data();
  void renameMovesTheStateOfTheNote();
  void indexOfVersion3IsBuiltAgain();
  void newFactsVersionReadsOnlyItsFormat();
  void fileOverTheLimitIsNotRead();
  void fileOverTheLimitStaysInTheList();
  void fileThatChangesItsFormatIsReadAgain();
  void backlinksOfAnImageHaveTheNotesThatShowIt();
};

void tst_DocumentIndex::init() { QTest::failOnWarning(); }

void tst_DocumentIndex::deletedDatabaseIsBuiltAgain() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"Budget.md"_s, "# Budget\n"));
  {
    auto index = data.openIndex();
    QVERIFY2(index, errorOf(index).constData());
    const auto scanned = index->scan();
    QVERIFY2(scanned, errorOf(scanned).constData());
  }
  QVERIFY(QFile::remove(data.indexPath()));

  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto scanned = index->scan();
  QVERIFY2(scanned, errorOf(scanned).constData());

  const auto notes = index->documentsIn({}, {}, {});
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), QStringList{u"Budget.md"_s});
}

void tst_DocumentIndex::tagsThatDifferInCaseOrFormAreOneTag() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"a.md"_s, u"#Travel #caf\u00e9\n"_s.toUtf8()));
  QVERIFY(data.put(u"b.md"_s, u"#travel #cafe\u0301\n"_s.toUtf8()));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto scanned = index->scan();
  QVERIFY2(scanned, errorOf(scanned).constData());

  const auto tags = index->tags();

  QVERIFY2(tags, errorOf(tags).constData());
  QCOMPARE(tags->size(), 2);
  QCOMPARE(tags->at(0).notes, 2);
  QCOMPARE(tags->at(1).notes, 2);
}

void tst_DocumentIndex::tagShowsInItsFirstForm() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"a.md"_s, "#Travel\n"));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto first = index->scan();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(data.put(u"b.md"_s, "#travel\n"));

  const auto second = index->scan();

  QVERIFY2(second, errorOf(second).constData());
  const auto tags = index->tags();
  QVERIFY2(tags, errorOf(tags).constData());
  QCOMPARE(tags->value(0).display, u"Travel"_s);
}

void tst_DocumentIndex::excludedFileHasNoRows() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"archive/Old.md"_s, "#secret\n"));
  QVERIFY(data.put(u"Plan.md"_s, "#plan\n"));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto first = index->scan();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(data.put(u".qtzettel/config.json"_s,
                   R"({"excluded_paths": ["/archive/"]})"));

  const auto second = index->scan();

  QVERIFY2(second, errorOf(second).constData());
  const auto tags = index->tags();
  QVERIFY2(tags, errorOf(tags).constData());
  QCOMPARE(tags->size(), 1);
  QCOMPARE(tags->value(0).display, u"plan"_s);
  const auto archived = index->documentsIn(u"archive"_s, {}, {});
  QVERIFY2(archived, errorOf(archived).constData());
  QCOMPARE(pathsOf(*archived), QStringList());
}

void tst_DocumentIndex::failedConfigurationLoadKeepsTheIndex() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"Plan.md"_s, "# Plan\n"));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto first = index->scan();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(data.put(u".qtzettel/config.json"_s, "<<<<<<< HEAD\n"));

  QVERIFY(!index->scan());

  const auto notes = index->documentsIn({}, {}, {});
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), QStringList{u"Plan.md"_s});
}

void tst_DocumentIndex::outsideChangeUpdatesTheTitle() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"Plan.md"_s, "# Old\n", dayOf2026(1)));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto first = index->scan();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(data.put(u"Plan.md"_s, "# New\n", dayOf2026(2)));

  const auto second = index->scan();

  QVERIFY2(second, errorOf(second).constData());
  const auto note = index->documentAt(u"Plan.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(note->has_value());
  QCOMPARE(note->value().title, u"New"_s);
}

void tst_DocumentIndex::deletedFileLeavesTheIndex() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"a.md"_s, "A\n"));
  QVERIFY(data.put(u"b.md"_s, "B\n"));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto first = index->scan();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(data.remove(u"b.md"_s));

  const auto second = index->scan();

  QVERIFY2(second, errorOf(second).constData());
  const auto notes = index->documentsIn({}, {}, {});
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), QStringList{u"a.md"_s});
}

void tst_DocumentIndex::openCountsSurviveARebuild() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"a.md"_s, "A\n"));
  QVERIFY(data.put(u"b.md"_s, "B\n"));
  {
    auto state = data.openState([] { return thursdayMorning(); });
    QVERIFY2(state, errorOf(state).constData());
    QVERIFY(state->recordOpen(u"b.md"_s));
    QVERIFY(state->recordOpen(u"b.md"_s));
    QVERIFY(state->recordOpen(u"a.md"_s));
  }
  {
    auto index = data.openIndex();
    QVERIFY2(index, errorOf(index).constData());
    const auto scanned = index->scan();
    QVERIFY2(scanned, errorOf(scanned).constData());
  }
  QVERIFY(QFile::remove(data.indexPath()));

  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto scanned = index->scan();
  QVERIFY2(scanned, errorOf(scanned).constData());
  auto state = data.openState([] { return thursdayMorning(); });
  QVERIFY2(state, errorOf(state).constData());
  const auto counts = state->openCounts();
  QVERIFY2(counts, errorOf(counts).constData());

  const auto notes = index->documentsIn(
      {}, {.key = SortKey::OpenCount, .direction = Qt::DescendingOrder},
      *counts);
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), (QStringList{u"b.md"_s, u"a.md"_s}));
}

void tst_DocumentIndex::noteOpenedLastComesFirstInTheRecentNotes() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QDateTime now = thursdayMorning();
  auto state = data.openState([&now] { return now; });
  QVERIFY2(state, errorOf(state).constData());
  for (const QString &path : {u"a.md"_s, u"b.md"_s, u"c.md"_s, u"a.md"_s}) {
    now = now.addSecs(60);
    QVERIFY(state->recordOpen(path));
  }

  const auto recent = state->recentNotes(10);

  QVERIFY2(recent, errorOf(recent).constData());
  QCOMPARE(*recent, (QStringList{u"a.md"_s, u"c.md"_s, u"b.md"_s}));
}

void tst_DocumentIndex::pinnedNotesComeFirstInEachSort() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  // By each key, the pinned note stands between the two other notes.
  QVERIFY(
      data.put(u"a.md"_s, "---\ndate: 20240101\n---\n# Apple\n", dayOf2026(1)));
  QVERIFY(data.put(u"m.md"_s,
                   "---\ndate: 20250601\npin: true\n---\n# Mango\nmore\n",
                   dayOf2026(2)));
  QVERIFY(data.put(u"z.md"_s,
                   "---\ndate: 20260101\n---\n# Zucchini\nmore words\n",
                   dayOf2026(3)));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto scanned = index->scan();
  QVERIFY2(scanned, errorOf(scanned).constData());
  const OpenCounts counts{{u"a.md"_s, 1}, {u"m.md"_s, 2}, {u"z.md"_s, 3}};

  for (const SortKey key :
       {SortKey::Title, SortKey::Modified, SortKey::Created, SortKey::Words,
        SortKey::FileName, SortKey::OpenCount}) {
    for (const Qt::SortOrder direction :
         {Qt::AscendingOrder, Qt::DescendingOrder}) {
      const auto notes =
          index->documentsIn({}, {.key = key, .direction = direction}, counts);
      QVERIFY2(notes, errorOf(notes).constData());
      QVERIFY2(notes->value(0).path == u"m.md",
               qPrintable(u"key %1, direction %2: %3"_s.arg(
                   QString::number(static_cast<int>(key)),
                   QString::number(static_cast<int>(direction)),
                   pathsOf(*notes).join(u", "_s))));
    }
  }
}

void tst_DocumentIndex::accentedTitleSortsWithItsLetter() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"1.md"_s, "# Zoe\n"));
  QVERIFY(data.put(u"2.md"_s, u"# \u00c9mile\n"_s.toUtf8()));
  QVERIFY(data.put(u"3.md"_s, "# Adam\n"));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto scanned = index->scan();
  QVERIFY2(scanned, errorOf(scanned).constData());

  const auto notes = index->documentsIn(
      {}, {.key = SortKey::Title, .direction = Qt::AscendingOrder}, {});

  QVERIFY2(notes, errorOf(notes).constData());
#ifdef Q_OS_ANDROID
  QEXPECT_FAIL("",
               "QCollator has no ICU on Android, and bionic compares code "
               "points: Adam, Zoe, then the accented name. The Android phase "
               "fixes the sort.",
               Abort);
#endif
  QCOMPARE(pathsOf(*notes), (QStringList{u"3.md"_s, u"2.md"_s, u"1.md"_s}));
}

void tst_DocumentIndex::configurationChangeRereadsEachNote() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"20260305 Plan.md"_s, "# Budget\n#draft #idea\n"));
  {
    auto index = data.openIndex();
    QVERIFY2(index, errorOf(index).constData());
    const auto first = index->scan();
    QVERIFY2(first, errorOf(first).constData());
    QVERIFY(
        data.put(u".qtzettel/config.json"_s,
                 R"({"uid_regex": "^\\d{8}", "excluded_tags": ["draft"]})"));

    const auto second = index->scan();

    QVERIFY2(second, errorOf(second).constData());
    const auto tags = index->tags();
    QVERIFY2(tags, errorOf(tags).constData());
    QCOMPARE(tags->size(), 1);
    QCOMPARE(tags->value(0).display, u"idea"_s);
    const auto byId = index->noteWithId(u"20260305"_s);
    QVERIFY2(byId, errorOf(byId).constData());
    QVERIFY(byId->has_value());
  }
  auto index = data.openIndex(TitleSource::FileName);
  QVERIFY2(index, errorOf(index).constData());

  const auto third = index->scan();

  QVERIFY2(third, errorOf(third).constData());
  const auto note = index->documentAt(u"20260305 Plan.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QCOMPARE(note->value_or(IndexedDocument()).title, u"20260305 Plan"_s);
}

void tst_DocumentIndex::corruptIndexIsBuiltAgain() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"Plan.md"_s, "# Plan\n"));
  QVERIFY(QDir().mkpath(QFileInfo(data.indexPath()).absolutePath()));
  QVERIFY(writeFile(data.indexPath(), "No SQLite database, just text.\n"));

  auto index = data.openIndex();

  QVERIFY2(index, errorOf(index).constData());
  const auto scanned = index->scan();
  QVERIFY2(scanned, errorOf(scanned).constData());
  const auto notes = index->documentsIn({}, {}, {});
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), QStringList{u"Plan.md"_s});
}

// An index with the header of SQLite and garbage after it failed the open of
// the repository at each start.
void tst_DocumentIndex::indexWithABrokenBodyIsBuiltAgain() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"Plan.md"_s, "# Plan\n"));
  QVERIFY(QDir().mkpath(QFileInfo(data.indexPath()).absolutePath()));
  QByteArray broken("SQLite format 3\0", 16);
  broken.append(QByteArray(4096, '\xa5'));
  QVERIFY(writeFile(data.indexPath(), broken));

  auto index = data.openIndex();

  QVERIFY2(index, errorOf(index).constData());
  const auto scanned = index->scan();
  QVERIFY2(scanned, errorOf(scanned).constData());
  const auto notes = index->documentsIn({}, {}, {});
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), QStringList{u"Plan.md"_s});
}

void tst_DocumentIndex::unreadableNoteDoesNotStopTheScan() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"a.md"_s, "# A\n", dayOf2026(1)));
  QVERIFY(data.put(u"b.md"_s, "# Old\n", dayOf2026(1)));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto first = index->scan();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(data.put(u"b.md"_s, "# New\n", dayOf2026(2)));
  QVERIFY(data.put(u"c.md"_s, "# C\n"));
  const PermissionChange locked(data.filePath(u"b.md"_s), {});
  QVERIFY(locked.isSet());

  const auto second = index->scan();

  QVERIFY2(second, errorOf(second).constData());
  QCOMPARE(*second, QStringList{u"b.md"_s});
  const auto notes = index->documentsIn(
      {}, {.key = SortKey::FileName, .direction = Qt::AscendingOrder}, {});
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), (QStringList{u"a.md"_s, u"b.md"_s, u"c.md"_s}));
  QCOMPARE(notes->value(1).title, u"Old"_s);
}

void tst_DocumentIndex::scanSkipsASymbolicLinkToAFolder() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"a.md"_s, "# A\n"));
  QVERIFY(QFile::link(u"."_s, data.filePath(u"loop"_s)));

  const auto index = data.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto notes = index->allDocuments();
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), QStringList{u"a.md"_s});
}

void tst_DocumentIndex::renameMovesTheStateOfTheNote_data() {
  QTest::addColumn<QString>("opened");
  QTest::addColumn<QString>("from");
  QTest::addColumn<QString>("target");
  QTest::addColumn<QString>("moved");
  QTest::newRow("note") << u"Plans/a.md"_s << u"Plans/a.md"_s << u"Plans/b.md"_s
                        << u"Plans/b.md"_s;
  QTest::newRow("folder") << u"Plans/a.md"_s << u"Plans"_s << u"Done"_s
                          << u"Done/a.md"_s;
}

void tst_DocumentIndex::renameMovesTheStateOfTheNote() {
  QFETCH(QString, opened);
  QFETCH(QString, from);
  QFETCH(QString, target);
  QFETCH(QString, moved);
  const IndexFixture data;
  QVERIFY(data.isValid());
  auto state = data.openState([] { return thursdayMorning(); });
  QVERIFY2(state, errorOf(state).constData());
  QVERIFY(state->recordOpen(opened));
  QVERIFY(state->recordOpen(opened));
  QVERIFY(state->recordOpen(u"Plans.md"_s));
  QVERIFY(state->setDocumentState(
      opened, QJsonObject{{u"cursor"_s, 3}, {u"locked"_s, true}}));

  const auto changed = state->move({.from = from, .to = target});

  QVERIFY2(changed, errorOf(changed).constData());
  const auto counts = state->openCounts();
  QVERIFY2(counts, errorOf(counts).constData());
  QCOMPARE(*counts, (OpenCounts{{moved, 2}, {u"Plans.md"_s, 1}}));
  const auto editor = state->documentState(moved);
  QVERIFY2(editor, errorOf(editor).constData());
  QCOMPARE(editor->value(u"cursor"_s).toInt(), 3);
  QVERIFY(editor->value(u"locked"_s).toBool());
}

void tst_DocumentIndex::indexOfVersion3IsBuiltAgain() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"Plan.md"_s, "# Plan\n"));
  {
    const auto old = SqlConnection::open(data.indexPath());
    QVERIFY2(old, errorOf(old).constData());
    for (const QStringView statement : version3Schema) {
      const auto ran = old->run(statement.toString());
      QVERIFY2(ran, errorOf(ran).constData());
    }
  }

  const auto index = data.scannedIndex();

  QVERIFY2(index, errorOf(index).constData());
  const auto documents = index->documentsIn({}, {}, {});
  QVERIFY2(documents, errorOf(documents).constData());
  QCOMPARE(pathsOf(*documents), QStringList{u"Plan.md"_s});
}

void tst_DocumentIndex::newFactsVersionReadsOnlyItsFormat() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"x.a"_s, "A\n"));
  QVERIFY(data.put(u"y.b"_s, "B\n"));
  int alphaReads = 0;
  int betaReads = 0;
  const FormatRegistry before = registryOf({{.id = u"alpha"_s,
                                             .extension = u"a"_s,
                                             .version = "1",
                                             .reads = &alphaReads},
                                            {.id = u"beta"_s,
                                             .extension = u"b"_s,
                                             .version = "1",
                                             .reads = &betaReads}});
  const auto first = scanWith(data, before);
  QVERIFY2(first, errorOf(first).constData());
  const FormatRegistry after = registryOf({{.id = u"alpha"_s,
                                            .extension = u"a"_s,
                                            .version = "1",
                                            .reads = &alphaReads},
                                           {.id = u"beta"_s,
                                            .extension = u"b"_s,
                                            .version = "2",
                                            .reads = &betaReads}});

  const auto second = scanWith(data, after);

  QVERIFY2(second, errorOf(second).constData());
  QCOMPARE(betaReads, 2);
  QCOMPARE(alphaReads, 1);
}

void tst_DocumentIndex::fileOverTheLimitIsNotRead() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"small.a"_s, "10 bytes.\n"));
  QVERIFY(data.put(u"large.a"_s, "11 bytes..\n"));
  int reads = 0;
  const FormatRegistry formats = registryOf({{.id = u"alpha"_s,
                                              .extension = u"a"_s,
                                              .version = "1",
                                              .reads = &reads}});

  const auto scanned = scanWith(data, formats);

  QVERIFY2(scanned, errorOf(scanned).constData());
  QCOMPARE(reads, 1);
}

void tst_DocumentIndex::fileOverTheLimitStaysInTheList() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"large.a"_s, "11 bytes..\n"));
  int reads = 0;
  const FormatRegistry formats = registryOf({{.id = u"alpha"_s,
                                              .extension = u"a"_s,
                                              .version = "1",
                                              .reads = &reads}});
  auto index = data.openIndex(formats);
  QVERIFY2(index, errorOf(index).constData());

  const auto scanned = index->scan();

  QVERIFY2(scanned, errorOf(scanned).constData());
  const auto documents = index->documentsIn({}, {}, {});
  QVERIFY2(documents, errorOf(documents).constData());
  QCOMPARE(pathsOf(*documents), QStringList{u"large.a"_s});
  QCOMPARE(documents->value(0).title, u"large"_s);
}

void tst_DocumentIndex::fileThatChangesItsFormatIsReadAgain() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"data.txt"_s, "A\n"));
  int reads = 0;
  const FormatRegistry before = registryOf({{.id = u"first"_s,
                                             .extension = u"txt"_s,
                                             .version = "1",
                                             .reads = &reads}});
  const auto first = scanWith(data, before);
  QVERIFY2(first, errorOf(first).constData());
  const FormatRegistry after = registryOf({{.id = u"second"_s,
                                            .extension = u"txt"_s,
                                            .version = "1",
                                            .reads = &reads}});
  auto index = data.openIndex(after);
  QVERIFY2(index, errorOf(index).constData());

  const auto scanned = index->scan();

  QVERIFY2(scanned, errorOf(scanned).constData());
  const auto document = index->documentAt(u"data.txt"_s);
  QVERIFY2(document, errorOf(document).constData());
  QVERIFY(document->has_value());
  QCOMPARE(document->value().title, u"second"_s);
  QCOMPARE(document->value().format, u"second"_s);
}

void tst_DocumentIndex::backlinksOfAnImageHaveTheNotesThatShowIt() {
  const IndexFixture data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"Trip.md"_s, "# Trip\n\n![The beach](photo.png)\n"));
  QVERIFY(data.put(u"Other.md"_s, "# Other\n"));
  QVERIFY(data.put(u"photo.png"_s, "PNG"));
  FormatRegistry formats;
  QVERIFY(formats.add(std::make_unique<MarkdownFormat>()));
  QVERIFY(formats.add(
      std::make_unique<TestFormat>(u"image"_s, QStringList{u"png"_s})));
  auto index = data.openIndex(formats);
  QVERIFY2(index, errorOf(index).constData());
  const auto scanned = index->scan();
  QVERIFY2(scanned, errorOf(scanned).constData());

  const auto backlinks = index->backlinks(u"photo.png"_s);

  QVERIFY2(backlinks, errorOf(backlinks).constData());
  QCOMPARE(pathsOf(*backlinks), QStringList{u"Trip.md"_s});
}

QTEST_GUILESS_MAIN(tst_DocumentIndex)
#include "tst_documentindex.moc"
