#include "apppaths.h"
#include "clock.h"
#include "localstate.h"
#include "noteindex.h"
#include "repository.h"
#include "testhelpers.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>
#include <QTime>
#include <QUuid>

#include <array>

using namespace Qt::StringLiterals;

namespace {

// A data folder with one repository.
class DataFolder {
public:
  [[nodiscard]] bool isValid() const { return m_data.isValid(); }

  // Writes a note. A valid `modified` becomes the time of the file.
  [[nodiscard]] bool put(const QString &path, QByteArrayView text,
                         const QDateTime &modified = {}) const {
    const QString file = notePath(path);
    if (!QDir().mkpath(QFileInfo(file).absolutePath()) ||
        !writeFile(file, text)) {
      return false;
    }
    QFile written(file);
    return !modified.isValid() ||
           (written.open(QIODevice::ReadWrite) &&
            written.setFileTime(modified, QFileDevice::FileModificationTime));
  }

  [[nodiscard]] bool remove(const QString &path) const {
    return QFile::remove(notePath(path));
  }

  [[nodiscard]] QString notePath(const QString &path) const {
    return m_data.filePath(AppPaths::repository(m_repository.id) + u'/' + path);
  }

  [[nodiscard]] QString indexPath() const {
    return m_data.filePath(AppPaths::index(m_repository.id));
  }

  [[nodiscard]] std::expected<NoteIndex, QString> openIndex() const {
    return NoteIndex::open(AppPaths(m_data.path()), m_repository);
  }

  [[nodiscard]] std::expected<LocalState, QString>
  openState(Clock clock) const {
    return LocalState::open(AppPaths(m_data.path()), m_repository.id,
                            std::move(clock));
  }

private:
  QTemporaryDir m_data;
  Repository m_repository{.id = QUuid::createUuid(),
                          .title = u"Notes"_s,
                          .hidden = false,
                          .properties = {}};
};

QStringList pathsOf(const QList<IndexedNote> &notes) {
  QStringList paths;
  paths.reserve(notes.size());
  for (const IndexedNote &note : notes) {
    paths.append(note.path);
  }
  return paths;
}

QDateTime dayOf2026(int day) { return {QDate(2026, 1, day), QTime(12, 0)}; }

} // namespace

class tst_NoteIndex : public QObject {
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
  void renameMovesTheOpenCount_data();
  void renameMovesTheOpenCount();
};

void tst_NoteIndex::init() { QTest::failOnWarning(); }

void tst_NoteIndex::deletedDatabaseIsBuiltAgain() {
  const DataFolder data;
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

  const auto notes = index->notesIn({}, {}, {});
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), QStringList{u"Budget.md"_s});
}

void tst_NoteIndex::tagsThatDifferInCaseOrFormAreOneTag() {
  const DataFolder data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"a.md"_s, u"#Travel #café\n"_s.toUtf8()));
  QVERIFY(data.put(u"b.md"_s, u"#travel #café\n"_s.toUtf8()));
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

void tst_NoteIndex::tagShowsInItsFirstForm() {
  const DataFolder data;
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

void tst_NoteIndex::excludedFileHasNoRows() {
  const DataFolder data;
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
  const auto archived = index->notesIn(u"archive"_s, {}, {});
  QVERIFY2(archived, errorOf(archived).constData());
  QCOMPARE(pathsOf(*archived), QStringList());
}

void tst_NoteIndex::failedConfigurationLoadKeepsTheIndex() {
  const DataFolder data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"Plan.md"_s, "# Plan\n"));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto first = index->scan();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(data.put(u".qtzettel/config.json"_s, "<<<<<<< HEAD\n"));

  QVERIFY(!index->scan());

  const auto notes = index->notesIn({}, {}, {});
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), QStringList{u"Plan.md"_s});
}

void tst_NoteIndex::outsideChangeUpdatesTheTitle() {
  const DataFolder data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"Plan.md"_s, "# Old\n", dayOf2026(1)));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto first = index->scan();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(data.put(u"Plan.md"_s, "# New\n", dayOf2026(2)));

  const auto second = index->scan();

  QVERIFY2(second, errorOf(second).constData());
  const auto note = index->noteAt(u"Plan.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(note->has_value());
  QCOMPARE(note->value().title, u"New"_s);
}

void tst_NoteIndex::deletedFileLeavesTheIndex() {
  const DataFolder data;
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
  const auto notes = index->notesIn({}, {}, {});
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), QStringList{u"a.md"_s});
}

void tst_NoteIndex::openCountsSurviveARebuild() {
  const DataFolder data;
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
    QVERIFY(index->scan());
  }
  QVERIFY(QFile::remove(data.indexPath()));

  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  QVERIFY(index->scan());
  auto state = data.openState([] { return thursdayMorning(); });
  QVERIFY2(state, errorOf(state).constData());
  const auto counts = state->openCounts();
  QVERIFY2(counts, errorOf(counts).constData());

  const auto notes = index->notesIn(
      {}, {.key = SortKey::OpenCount, .direction = Qt::DescendingOrder},
      *counts);
  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), (QStringList{u"b.md"_s, u"a.md"_s}));
}

void tst_NoteIndex::noteOpenedLastComesFirstInTheRecentNotes() {
  const DataFolder data;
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

void tst_NoteIndex::pinnedNotesComeFirstInEachSort() {
  const DataFolder data;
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
          index->notesIn({}, {.key = key, .direction = direction}, counts);
      QVERIFY2(notes, errorOf(notes).constData());
      QVERIFY2(notes->value(0).path == u"m.md",
               qPrintable(u"key %1, direction %2: %3"_s.arg(
                   QString::number(static_cast<int>(key)),
                   QString::number(static_cast<int>(direction)),
                   pathsOf(*notes).join(u", "_s))));
    }
  }
}

void tst_NoteIndex::accentedTitleSortsWithItsLetter() {
  const DataFolder data;
  QVERIFY(data.isValid());
  QVERIFY(data.put(u"1.md"_s, "# Zoe\n"));
  QVERIFY(data.put(u"2.md"_s, u"# Émile\n"_s.toUtf8()));
  QVERIFY(data.put(u"3.md"_s, "# Adam\n"));
  auto index = data.openIndex();
  QVERIFY2(index, errorOf(index).constData());
  const auto scanned = index->scan();
  QVERIFY2(scanned, errorOf(scanned).constData());

  const auto notes = index->notesIn(
      {}, {.key = SortKey::Title, .direction = Qt::AscendingOrder}, {});

  QVERIFY2(notes, errorOf(notes).constData());
  QCOMPARE(pathsOf(*notes), (QStringList{u"3.md"_s, u"2.md"_s, u"1.md"_s}));
}

void tst_NoteIndex::renameMovesTheOpenCount_data() {
  QTest::addColumn<QString>("opened");
  QTest::addColumn<QString>("from");
  QTest::addColumn<QString>("target");
  QTest::addColumn<QString>("moved");
  QTest::newRow("note") << u"Plans/a.md"_s << u"Plans/a.md"_s << u"Plans/b.md"_s
                        << u"Plans/b.md"_s;
  QTest::newRow("folder") << u"Plans/a.md"_s << u"Plans"_s << u"Done"_s
                          << u"Done/a.md"_s;
}

void tst_NoteIndex::renameMovesTheOpenCount() {
  QFETCH(QString, opened);
  QFETCH(QString, from);
  QFETCH(QString, target);
  QFETCH(QString, moved);
  const DataFolder data;
  QVERIFY(data.isValid());
  auto state = data.openState([] { return thursdayMorning(); });
  QVERIFY2(state, errorOf(state).constData());
  QVERIFY(state->recordOpen(opened));
  QVERIFY(state->recordOpen(opened));
  QVERIFY(state->recordOpen(u"Plans.md"_s));

  const auto changed = state->move({.from = from, .to = target});

  QVERIFY2(changed, errorOf(changed).constData());
  const auto counts = state->openCounts();
  QVERIFY2(counts, errorOf(counts).constData());
  QCOMPARE(*counts, (OpenCounts{{moved, 2}, {u"Plans.md"_s, 1}}));
}

QTEST_GUILESS_MAIN(tst_NoteIndex)
#include "tst_noteindex.moc"
