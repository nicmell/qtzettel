#include "documentindex.h"
#include "indexfixture.h"
#include "localstate.h"
#include "testhelpers.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTest>
#include <QTime>

using namespace Qt::StringLiterals;

namespace {

QDateTime dayOf2026(int day) { return {QDate(2026, 1, day), QTime(12, 0)}; }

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
  void unreadableNoteDoesNotStopTheScan();
  void scanSkipsASymbolicLinkToAFolder();
  void renameMovesTheStateOfTheNote_data();
  void renameMovesTheStateOfTheNote();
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
  QVERIFY(state->setEditorState(opened, {.cursor = 3, .locked = true}));

  const auto changed = state->move({.from = from, .to = target});

  QVERIFY2(changed, errorOf(changed).constData());
  const auto counts = state->openCounts();
  QVERIFY2(counts, errorOf(counts).constData());
  QCOMPARE(*counts, (OpenCounts{{moved, 2}, {u"Plans.md"_s, 1}}));
  const auto editor = state->editorState(moved);
  QVERIFY2(editor, errorOf(editor).constData());
  QCOMPARE(editor->cursor, 3);
  QVERIFY(editor->locked);
}

QTEST_GUILESS_MAIN(tst_DocumentIndex)
#include "tst_documentindex.moc"
