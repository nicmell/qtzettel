#include "clock.h"
#include "noteformats.h"
#include "notestore.h"
#include "repository.h"
#include "testhelpers.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <array>
#include <sys/time.h>
#include <variant>

using namespace Qt::StringLiterals;

namespace {

NoteStore storeAt(const QTemporaryDir &root,
                  const RepositoryProperties &properties = {}) {
  return {QUrl::fromLocalFile(root.path()), properties, noteFormats(),
          [] { return thursdayMorning(); }};
}

bool setModified(const QString &path, const QDateTime &time) {
  const timeval seconds{.tv_sec = time.toSecsSinceEpoch(), .tv_usec = 0};
  const std::array<timeval, 2> times{seconds, seconds};
  return ::utimes(QFile::encodeName(path).constData(), times.data()) == 0;
}

QStringList filesIn(const QTemporaryDir &root) {
  return QDir(root.path()).entryList(QDir::Files | QDir::Hidden, QDir::Name);
}

} // namespace

class tst_NoteStore : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void saveWritesAConflictCopyAfterAnOutsideChange_data();
  void saveWritesAConflictCopyAfterAnOutsideChange();
  void saveWritesAConflictCopyAfterAnOutsideDelete();
  void saveKeepsCrlfLineEndings();
  void strayCarriageReturnSurvivesASave();
  void sameContentWithANewTimeIsNotAConflict();
  void renameWithoutExtensionKeepsTheOldExtension();
  void renameRefusesANameThatExists();
  void failedSaveKeepsTheOldContent();
  void noTemporaryFileStaysAfterASave();
  void firstHeadingKeepsTheTypedTitle();
  void newNoteNameStartsWithTheDate();
  void secondNoteWithTheSameTitleGetsItsOwnName();
  void moveOf1200FilesToAnotherRepositoryLosesNone();
  void stoppedMoveKeepsEachFileOnOneSide();
  void listOfAMissingFolderIsAnError();
  void fileThatASaveCannotKeepOpensReadOnly_data();
  void fileThatASaveCannotKeepOpensReadOnly();
  void moveOntoANameThatExistsKeepsBothNotes_data();
  void moveOntoANameThatExistsKeepsBothNotes();
  void secondConflictCopyInOneSecondKeepsTheFirst();
  void saveKeepsTheByteOrderMark();
  void utf16NoteSavesInUtf16();
  void emptyNoteKeepsItsByteOrderMark();
  void moveStopsAtAFolderThatCannotBeListed();
  void saveAfterItsFolderWentAwayWritesAConflictCopy();
  void longNameSaves();
  void conflictCopyOfALongNameKeepsTheText();
  void longTitleGivesANameThatFits();
  void renameOntoAnotherNoteByCaseIsRefused();
  void copyIntoItselfIsRefused();
};

void tst_NoteStore::init() { QTest::failOnWarning(); }

void tst_NoteStore::saveWritesAConflictCopyAfterAnOutsideChange_data() {
  QTest::addColumn<QByteArray>("outside");
  QTest::newRow("new size") << "changed outside\n"_ba;
  QTest::newRow("same size") << "FIRST\n"_ba;
}

void tst_NoteStore::saveWritesAConflictCopyAfterAnOutsideChange() {
  QFETCH(QByteArray, outside);
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "first\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QFile changed(root.filePath(u"Ideas.md"_s));
  QVERIFY(changed.open(QIODevice::WriteOnly));
  QCOMPARE(changed.write(outside), outside.size());
  QVERIFY(changed.flush());
  QVERIFY(changed.setFileTime(thursdayMorning().addDays(1),
                              QFileDevice::FileModificationTime));
  changed.close();

  const auto saved = store.save(u"Ideas.md"_s, u"edited\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  const auto *copy = std::get_if<ConflictCopy>(&*saved);
  QVERIFY(copy);
  QCOMPARE(copy->path, u"Ideas (conflict 2026-03-05 091500).md"_s);
  QCOMPARE(contentOf(root.filePath(copy->path)), "edited\n"_ba);
  QCOMPARE(contentOf(root.filePath(u"Ideas.md"_s)), outside);
}

void tst_NoteStore::saveWritesAConflictCopyAfterAnOutsideDelete() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "first\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(QFile::remove(root.filePath(u"Ideas.md"_s)));

  const auto saved = store.save(u"Ideas.md"_s, u"edited\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  const auto *copy = std::get_if<ConflictCopy>(&*saved);
  QVERIFY(copy);
  QCOMPARE(contentOf(root.filePath(copy->path)), "edited\n"_ba);
  QVERIFY(!QFileInfo::exists(root.filePath(u"Ideas.md"_s)));
}

void tst_NoteStore::saveKeepsCrlfLineEndings() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "a\r\nb\r\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved =
      store.save(u"Ideas.md"_s, note->text + u"c\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root.filePath(u"Ideas.md"_s)), "a\r\nb\r\nc\r\n"_ba);
}

void tst_NoteStore::strayCarriageReturnSurvivesASave() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "a\r\r\nb\r\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved =
      store.save(u"Ideas.md"_s, note->text + u"c\n"_s, note->file);

  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root.filePath(u"Ideas.md"_s)), "a\r\r\nb\r\nc\r\n"_ba);
}

void tst_NoteStore::sameContentWithANewTimeIsNotAConflict() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "same\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QFile touched(root.filePath(u"Ideas.md"_s));
  QVERIFY(touched.open(QIODevice::ReadWrite));
  QVERIFY(touched.setFileTime(thursdayMorning().addDays(-1),
                              QFileDevice::FileModificationTime));
  touched.close();

  const auto saved = store.save(u"Ideas.md"_s, u"edited\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QVERIFY(std::get_if<NoteStamp>(&*saved));
  QCOMPARE(filesIn(root), QStringList{u"Ideas.md"_s});
  QCOMPARE(contentOf(root.filePath(u"Ideas.md"_s)), "edited\n"_ba);
}

void tst_NoteStore::renameWithoutExtensionKeepsTheOldExtension() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "ideas\n"));
  NoteStore store = storeAt(root);

  const auto renamed =
      store.rename({.path = u"Ideas.md"_s, .newName = u"Thoughts"_s});
  QVERIFY2(renamed, errorOf(renamed).constData());
  QCOMPARE(*renamed, u"Thoughts.md"_s);
  QCOMPARE(filesIn(root), QStringList{u"Thoughts.md"_s});
}

void tst_NoteStore::renameRefusesANameThatExists() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"A.md"_s), "a\n"));
  QVERIFY(writeFile(root.filePath(u"B.md"_s), "b\n"));
  NoteStore store = storeAt(root);

  QVERIFY(!store.rename({.path = u"A.md"_s, .newName = u"B"_s}));
  QCOMPARE(contentOf(root.filePath(u"A.md"_s)), "a\n"_ba);
  QCOMPARE(contentOf(root.filePath(u"B.md"_s)), "b\n"_ba);
}

void tst_NoteStore::failedSaveKeepsTheOldContent() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "old\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  {
    const FileSizeLimit limit(64);
    QVERIFY(limit.isSet());
    QVERIFY(!store.save(u"Ideas.md"_s, QString(1000, u'x'), note->file));
  }
  QCOMPARE(contentOf(root.filePath(u"Ideas.md"_s)), "old\n"_ba);
  QCOMPARE(filesIn(root), QStringList{u"Ideas.md"_s});
}

void tst_NoteStore::noTemporaryFileStaysAfterASave() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "old\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved = store.save(u"Ideas.md"_s, u"new\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(filesIn(root), QStringList{u"Ideas.md"_s});
}

void tst_NoteStore::firstHeadingKeepsTheTypedTitle() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  NoteStore store = storeAt(root);

  const auto created =
      store.createNote({.folder = QString(), .title = u"What? Why: now"_s});
  QVERIFY2(created, errorOf(created).constData());
  QCOMPARE(*created, u"What_ Why_ now.md"_s);
  QVERIFY(contentOf(root.filePath(*created)).startsWith("# What? Why: now\n"));
}

void tst_NoteStore::newNoteNameStartsWithTheDate() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  RepositoryProperties properties;
  properties.dateFormat = u"yyyyMMdd"_s;
  NoteStore store = storeAt(root, properties);

  const auto created =
      store.createNote({.folder = QString(), .title = u"Budget"_s});
  QVERIFY2(created, errorOf(created).constData());
  QCOMPARE(*created, u"20260305 Budget.md"_s);
}

void tst_NoteStore::secondNoteWithTheSameTitleGetsItsOwnName() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  NoteStore store = storeAt(root);
  const auto first =
      store.createNote({.folder = QString(), .title = u"Ideas"_s});
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(writeFile(root.filePath(*first), "mine\n"));

  const auto second =
      store.createNote({.folder = QString(), .title = u"Ideas"_s});
  QVERIFY2(second, errorOf(second).constData());
  QCOMPARE(*second, u"Ideas 2.md"_s);
  QCOMPARE(contentOf(root.filePath(*first)), "mine\n"_ba);
}

void tst_NoteStore::moveOf1200FilesToAnotherRepositoryLosesNone() {
  const QTemporaryDir sourceRoot;
  const QTemporaryDir targetRoot;
  QVERIFY(sourceRoot.isValid() && targetRoot.isValid());
  QStringList paths;
  paths.reserve(1200);
  for (int i = 0; i < 1200; ++i) {
    paths.append(u"note %1.md"_s.arg(i));
    QVERIFY(
        writeFile(sourceRoot.filePath(paths.last()), QByteArray::number(i)));
  }
  NoteStore source = storeAt(sourceRoot);
  NoteStore target = storeAt(targetRoot);

  const auto moved = source.move(paths, target, QString());
  QVERIFY2(moved, errorOf(moved).constData());
  QCOMPARE(filesIn(sourceRoot), QStringList());
  for (int i = 0; i < 1200; ++i) {
    QCOMPARE(contentOf(targetRoot.filePath(paths.at(i))),
             QByteArray::number(i));
  }
}

void tst_NoteStore::stoppedMoveKeepsEachFileOnOneSide() {
  const QTemporaryDir sourceRoot;
  const QTemporaryDir targetRoot;
  QVERIFY(sourceRoot.isValid() && targetRoot.isValid());
  const QStringList paths{u"a.md"_s, u"b.md"_s, u"c.md"_s, u"d.md"_s};
  for (const QString &path : paths) {
    QVERIFY(writeFile(sourceRoot.filePath(path), path.toUtf8()));
  }
  QVERIFY(QFile::setPermissions(sourceRoot.filePath(u"c.md"_s), {}));
  NoteStore source = storeAt(sourceRoot);
  NoteStore target = storeAt(targetRoot);

  QVERIFY(!source.move(paths, target, QString()));
  for (const QString &path : paths) {
    const bool inSource = QFileInfo::exists(sourceRoot.filePath(path));
    const bool inTarget = QFileInfo::exists(targetRoot.filePath(path));
    QVERIFY2(inSource != inTarget, qPrintable(path));
  }
}

void tst_NoteStore::listOfAMissingFolderIsAnError() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u"empty"_s));
  const NoteStore store = storeAt(root);

  const auto empty = store.list(u"empty"_s);
  QVERIFY2(empty, errorOf(empty).constData());
  QVERIFY(empty->isEmpty());
  QVERIFY(!store.list(u"missing"_s));
}

void tst_NoteStore::fileThatASaveCannotKeepOpensReadOnly_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::newRow("Latin-1 with no byte order mark") << "caf\xe9\n"_ba;
  QTest::newRow("UTF-16 with an odd byte count") << "\xFF\xFE"
                                                    "A\x00\n\x00"
                                                    "B"_ba;
  QTest::newRow("LF with one CRLF line") << "a\nb\r\nc\n"_ba;
  QTest::newRow("CRLF with one LF line") << "a\r\nb\nc\r\n"_ba;
}

void tst_NoteStore::fileThatASaveCannotKeepOpensReadOnly() {
  QFETCH(QByteArray, bytes);
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Broken.md"_s), bytes));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Broken.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  QVERIFY(!note->file.lossless);
  QVERIFY(!store.save(u"Broken.md"_s, note->text, note->file));
  QCOMPARE(contentOf(root.filePath(u"Broken.md"_s)), bytes);
}

void tst_NoteStore::moveOntoANameThatExistsKeepsBothNotes_data() {
  QTest::addColumn<bool>("sameRepository");
  QTest::addColumn<QString>("folder");
  QTest::newRow("inside one repository") << true << u"folder"_s;
  QTest::newRow("to another repository") << false << QString();
}

void tst_NoteStore::moveOntoANameThatExistsKeepsBothNotes() {
  QFETCH(bool, sameRepository);
  QFETCH(QString, folder);
  const QTemporaryDir sourceRoot;
  const QTemporaryDir otherRoot;
  QVERIFY(sourceRoot.isValid() && otherRoot.isValid());
  const QTemporaryDir &targetRoot = sameRepository ? sourceRoot : otherRoot;
  const QString prefix = folder.isEmpty() ? QString() : folder + u'/';
  QVERIFY(QDir(targetRoot.path()).mkpath(folder.isEmpty() ? u"."_s : folder));
  QVERIFY(writeFile(sourceRoot.filePath(u"Ideas.md"_s), "moved\n"));
  QVERIFY(writeFile(targetRoot.filePath(prefix + u"Ideas.md"_s), "kept\n"));
  NoteStore source = storeAt(sourceRoot);
  NoteStore otherStore = storeAt(otherRoot);
  NoteStore &target = sameRepository ? source : otherStore;

  const auto moved = source.move({u"Ideas.md"_s}, target, folder);
  QVERIFY2(moved, errorOf(moved).constData());
  QCOMPARE(*moved, QStringList{prefix + u"Ideas 2.md"_s});
  QCOMPARE(contentOf(targetRoot.filePath(prefix + u"Ideas.md"_s)), "kept\n"_ba);
  QCOMPARE(contentOf(targetRoot.filePath(prefix + u"Ideas 2.md"_s)),
           "moved\n"_ba);
}

void tst_NoteStore::secondConflictCopyInOneSecondKeepsTheFirst() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "first\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "changed outside\n"));

  const auto first = store.save(u"Ideas.md"_s, u"one\n"_s, note->file);
  const auto second = store.save(u"Ideas.md"_s, u"two\n"_s, note->file);
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY2(second, errorOf(second).constData());
  const auto *firstCopy = std::get_if<ConflictCopy>(&*first);
  const auto *secondCopy = std::get_if<ConflictCopy>(&*second);
  QVERIFY(firstCopy && secondCopy);
  QCOMPARE(contentOf(root.filePath(firstCopy->path)), "one\n"_ba);
  QCOMPARE(contentOf(root.filePath(secondCopy->path)), "two\n"_ba);
}

void tst_NoteStore::saveKeepsTheByteOrderMark() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "\xEF\xBB\xBF# Ideas\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved =
      store.save(u"Ideas.md"_s, note->text + u"more\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root.filePath(u"Ideas.md"_s)),
           "\xEF\xBB\xBF# Ideas\nmore\n"_ba);
}

void tst_NoteStore::utf16NoteSavesInUtf16() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Wide.txt"_s),
                    "\xFF\xFE\xE9\x00\r\x00\n\x00"_ba));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Wide.txt"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved =
      store.save(u"Wide.txt"_s, note->text + u"b\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root.filePath(u"Wide.txt"_s)),
           "\xFF\xFE\xE9\x00\r\x00\n\x00"
           "b\x00\r\x00\n\x00"_ba);
}

void tst_NoteStore::emptyNoteKeepsItsByteOrderMark() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Empty.md"_s), "\xEF\xBB\xBF"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Empty.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved = store.save(u"Empty.md"_s, QString(), note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root.filePath(u"Empty.md"_s)), "\xEF\xBB\xBF"_ba);
}

void tst_NoteStore::moveStopsAtAFolderThatCannotBeListed() {
  const QTemporaryDir sourceRoot;
  const QTemporaryDir targetRoot;
  QVERIFY(sourceRoot.isValid() && targetRoot.isValid());
  QVERIFY(QDir(sourceRoot.path()).mkpath(u"Projects/Locked"_s));
  QVERIFY(writeFile(sourceRoot.filePath(u"Projects/Plan.md"_s), "plan\n"));
  QVERIFY(writeFile(sourceRoot.filePath(u"Projects/Locked/Secret.md"_s),
                    "secret\n"));
  const PermissionChange locked(sourceRoot.filePath(u"Projects/Locked"_s),
                                QFileDevice::WriteOwner |
                                    QFileDevice::ExeOwner);
  QVERIFY(locked.isSet());
  NoteStore source = storeAt(sourceRoot);
  NoteStore target = storeAt(targetRoot);

  QVERIFY(!source.move({u"Projects"_s}, target, QString()));
  QCOMPARE(contentOf(sourceRoot.filePath(u"Projects/Plan.md"_s)), "plan\n"_ba);
  QVERIFY(
      QFileInfo::exists(sourceRoot.filePath(u"Projects/Locked/Secret.md"_s)));
  QVERIFY(!QFileInfo::exists(targetRoot.filePath(u"Projects"_s)));
}

void tst_NoteStore::saveAfterItsFolderWentAwayWritesAConflictCopy() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u"Projects"_s));
  QVERIFY(writeFile(root.filePath(u"Projects/Ideas.md"_s), "first\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Projects/Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(QDir(root.filePath(u"Projects"_s)).removeRecursively());

  const auto saved =
      store.save(u"Projects/Ideas.md"_s, u"edited\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  const auto *copy = std::get_if<ConflictCopy>(&*saved);
  QVERIFY(copy);
  QCOMPARE(contentOf(root.filePath(copy->path)), "edited\n"_ba);
}

void tst_NoteStore::longNameSaves() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  const QString name = QString(247, u'n') + u".md"_s;
  QVERIFY(writeFile(root.filePath(name), "old\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(name);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved = store.save(name, u"new\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root.filePath(name)), "new\n"_ba);
}

void tst_NoteStore::conflictCopyOfALongNameKeepsTheText() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  const QString name = QString(247, u'n') + u".md"_s;
  QVERIFY(writeFile(root.filePath(name), "first\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(name);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(writeFile(root.filePath(name), "changed outside\n"));

  const auto saved = store.save(name, u"edited\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  const auto *copy = std::get_if<ConflictCopy>(&*saved);
  QVERIFY(copy);
  QCOMPARE_LE(copy->path.toUtf8().size(), 255);
  QCOMPARE(contentOf(root.filePath(copy->path)), "edited\n"_ba);
}

void tst_NoteStore::longTitleGivesANameThatFits() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  NoteStore store = storeAt(root);
  const QString title = QString(300, u't');

  const auto created = store.createNote({.folder = QString(), .title = title});
  QVERIFY2(created, errorOf(created).constData());
  QCOMPARE_LE(created->toUtf8().size(), 255);
  QVERIFY(contentOf(root.filePath(*created)).startsWith("# " + title.toUtf8()));
}

void tst_NoteStore::renameOntoAnotherNoteByCaseIsRefused() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"note.md"_s), "lower\n"));
  if (QFileInfo::exists(root.filePath(u"NOTE.md"_s))) {
    QSKIP("The temporary folder ignores letter case.");
  }
  QVERIFY(writeFile(root.filePath(u"Note.md"_s), "upper\n"));
  NoteStore store = storeAt(root);

  QVERIFY(!store.rename({.path = u"note.md"_s, .newName = u"Note"_s}));
  QCOMPARE(contentOf(root.filePath(u"note.md"_s)), "lower\n"_ba);
  QCOMPARE(contentOf(root.filePath(u"Note.md"_s)), "upper\n"_ba);
}

void tst_NoteStore::copyIntoItselfIsRefused() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  const QString inner = root.filePath(u"Folder/Inner"_s);
  QVERIFY(QDir().mkpath(inner));
  QVERIFY(writeFile(inner + u"/a.md"_s, "# A\n"));
  // A copy that starts writes into the folder, which changes its time.
  QVERIFY(setModified(inner, thursdayMorning()));
  NoteStore store = storeAt(root);

  const auto copied = store.copy({u"Folder"_s}, store, u"Folder/Inner"_s);
  const auto moved = store.move({u"Folder"_s}, store, u"Folder/Inner"_s);

  QVERIFY(!copied);
  QVERIFY(!moved);
  QCOMPARE(QFileInfo(inner).lastModified(), thursdayMorning());
}

QTEST_GUILESS_MAIN(tst_NoteStore)
#include "tst_notestore.moc"
