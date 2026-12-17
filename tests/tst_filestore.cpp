#include "clock.h"
#include "filestore.h"
#include "markdownformat.h"
#include "noteformats.h"
#include "repository.h"
#include "testhelpers.h"
#include "textfile.h"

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

FileStore storeAt(const QTemporaryDir &root) {
  return {QUrl::fromLocalFile(root.path()), noteFormats(),
          [] { return thursdayMorning(); }};
}

// `text` in UTF-8 with LF line endings.
QByteArray encoded(QStringView text) {
  return encodeText(text, TextFile{}).value_or(QByteArray());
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

class tst_FileStore : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void saveWritesAConflictCopyAfterAnOutsideChange_data();
  void saveWritesAConflictCopyAfterAnOutsideChange();
  void saveWritesAConflictCopyAfterAnOutsideDelete();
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
  void moveOntoANameThatExistsKeepsBothNotes_data();
  void moveOntoANameThatExistsKeepsBothNotes();
  void secondConflictCopyInOneSecondKeepsTheFirst();
  void moveStopsAtAFolderThatCannotBeListed();
  void saveAfterItsFolderWentAwayWritesAConflictCopy();
  void longNameSaves();
  void conflictCopyOfALongNameKeepsTheText();
  void longTitleGivesANameThatFits();
  void renameOntoAnotherNoteByCaseIsRefused();
  void copyIntoItselfIsRefused();
  void copyOfAFolderSkipsItsLinks();
  void bytesOfAnImageStay();
  void moveOfALinkToAnotherRepositoryKeepsIt();
  void moveOfAFolderWithALinkKeepsTheLink();
  void createInAFolderThatCannotBeWrittenGivesTheReason();
};

void tst_FileStore::init() { QTest::failOnWarning(); }

void tst_FileStore::saveWritesAConflictCopyAfterAnOutsideChange_data() {
  QTest::addColumn<QByteArray>("outside");
  QTest::newRow("new size") << "changed outside\n"_ba;
  QTest::newRow("same size") << "FIRST\n"_ba;
}

void tst_FileStore::saveWritesAConflictCopyAfterAnOutsideChange() {
  QFETCH(QByteArray, outside);
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "first\n"));
  FileStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QFile changed(root.filePath(u"Ideas.md"_s));
  QVERIFY(changed.open(QIODevice::WriteOnly));
  QCOMPARE(changed.write(outside), outside.size());
  QVERIFY(changed.flush());
  QVERIFY(changed.setFileTime(thursdayMorning().addDays(1),
                              QFileDevice::FileModificationTime));
  changed.close();

  const auto saved =
      store.save(u"Ideas.md"_s, encoded(u"edited\n"_s), note->stamp);
  QVERIFY2(saved, errorOf(saved).constData());
  const auto *copy = std::get_if<ConflictCopy>(&*saved);
  QVERIFY(copy);
  QCOMPARE(copy->path, u"Ideas (conflict 2026-03-05 091500).md"_s);
  QCOMPARE(contentOf(root.filePath(copy->path)), "edited\n"_ba);
  QCOMPARE(contentOf(root.filePath(u"Ideas.md"_s)), outside);
}

void tst_FileStore::saveWritesAConflictCopyAfterAnOutsideDelete() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "first\n"));
  FileStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(QFile::remove(root.filePath(u"Ideas.md"_s)));

  const auto saved =
      store.save(u"Ideas.md"_s, encoded(u"edited\n"_s), note->stamp);
  QVERIFY2(saved, errorOf(saved).constData());
  const auto *copy = std::get_if<ConflictCopy>(&*saved);
  QVERIFY(copy);
  QCOMPARE(contentOf(root.filePath(copy->path)), "edited\n"_ba);
  QVERIFY(!QFileInfo::exists(root.filePath(u"Ideas.md"_s)));
}

void tst_FileStore::sameContentWithANewTimeIsNotAConflict() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "same\n"));
  FileStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QFile touched(root.filePath(u"Ideas.md"_s));
  QVERIFY(touched.open(QIODevice::ReadWrite));
  QVERIFY(touched.setFileTime(thursdayMorning().addDays(-1),
                              QFileDevice::FileModificationTime));
  touched.close();

  const auto saved =
      store.save(u"Ideas.md"_s, encoded(u"edited\n"_s), note->stamp);
  QVERIFY2(saved, errorOf(saved).constData());
  QVERIFY(std::get_if<FileStamp>(&*saved));
  QCOMPARE(filesIn(root), QStringList{u"Ideas.md"_s});
  QCOMPARE(contentOf(root.filePath(u"Ideas.md"_s)), "edited\n"_ba);
}

void tst_FileStore::renameWithoutExtensionKeepsTheOldExtension() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "ideas\n"));
  FileStore store = storeAt(root);

  const auto renamed =
      store.rename({.path = u"Ideas.md"_s, .newName = u"Thoughts"_s});
  QVERIFY2(renamed, errorOf(renamed).constData());
  QCOMPARE(*renamed, u"Thoughts.md"_s);
  QCOMPARE(filesIn(root), QStringList{u"Thoughts.md"_s});
}

void tst_FileStore::renameRefusesANameThatExists() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"A.md"_s), "a\n"));
  QVERIFY(writeFile(root.filePath(u"B.md"_s), "b\n"));
  FileStore store = storeAt(root);

  QVERIFY(!store.rename({.path = u"A.md"_s, .newName = u"B"_s}));
  QCOMPARE(contentOf(root.filePath(u"A.md"_s)), "a\n"_ba);
  QCOMPARE(contentOf(root.filePath(u"B.md"_s)), "b\n"_ba);
}

void tst_FileStore::failedSaveKeepsTheOldContent() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "old\n"));
  FileStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  {
    const FileSizeLimit limit(64);
    QVERIFY(limit.isSet());
    QVERIFY(
        !store.save(u"Ideas.md"_s, encoded(QString(1000, u'x')), note->stamp));
  }
  QCOMPARE(contentOf(root.filePath(u"Ideas.md"_s)), "old\n"_ba);
  QCOMPARE(filesIn(root), QStringList{u"Ideas.md"_s});
}

void tst_FileStore::noTemporaryFileStaysAfterASave() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "old\n"));
  FileStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved =
      store.save(u"Ideas.md"_s, encoded(u"new\n"_s), note->stamp);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(filesIn(root), QStringList{u"Ideas.md"_s});
}

void tst_FileStore::firstHeadingKeepsTheTypedTitle() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  FileStore store = storeAt(root);

  const auto created =
      createNote(store, {.folder = QString(), .title = u"What? Why: now"_s},
                 RepositoryProperties(), thursdayMorning());
  QVERIFY2(created, errorOf(created).constData());
  QCOMPARE(*created, u"What_ Why_ now.md"_s);
  QVERIFY(contentOf(root.filePath(*created)).startsWith("# What? Why: now\n"));
}

void tst_FileStore::newNoteNameStartsWithTheDate() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  RepositoryProperties properties;
  properties.dateFormat = u"yyyyMMdd"_s;
  FileStore store = storeAt(root);

  const auto created =
      createNote(store, {.folder = QString(), .title = u"Budget"_s}, properties,
                 thursdayMorning());
  QVERIFY2(created, errorOf(created).constData());
  QCOMPARE(*created, u"20260305 Budget.md"_s);
}

void tst_FileStore::secondNoteWithTheSameTitleGetsItsOwnName() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  FileStore store = storeAt(root);
  const auto first =
      createNote(store, {.folder = QString(), .title = u"Ideas"_s},
                 RepositoryProperties(), thursdayMorning());
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(writeFile(root.filePath(*first), "mine\n"));

  const auto second =
      createNote(store, {.folder = QString(), .title = u"Ideas"_s},
                 RepositoryProperties(), thursdayMorning());
  QVERIFY2(second, errorOf(second).constData());
  QCOMPARE(*second, u"Ideas 2.md"_s);
  QCOMPARE(contentOf(root.filePath(*first)), "mine\n"_ba);
}

void tst_FileStore::moveOf1200FilesToAnotherRepositoryLosesNone() {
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
  FileStore source = storeAt(sourceRoot);
  FileStore target = storeAt(targetRoot);

  const auto moved = source.move(paths, target, QString());
  QVERIFY2(moved, errorOf(moved).constData());
  QCOMPARE(filesIn(sourceRoot), QStringList());
  for (int i = 0; i < 1200; ++i) {
    QCOMPARE(contentOf(targetRoot.filePath(paths.at(i))),
             QByteArray::number(i));
  }
}

void tst_FileStore::stoppedMoveKeepsEachFileOnOneSide() {
  const QTemporaryDir sourceRoot;
  const QTemporaryDir targetRoot;
  QVERIFY(sourceRoot.isValid() && targetRoot.isValid());
  const QStringList paths{u"a.md"_s, u"b.md"_s, u"c.md"_s, u"d.md"_s};
  for (const QString &path : paths) {
    QVERIFY(writeFile(sourceRoot.filePath(path), path.toUtf8()));
  }
  QVERIFY(QFile::setPermissions(sourceRoot.filePath(u"c.md"_s), {}));
  FileStore source = storeAt(sourceRoot);
  FileStore target = storeAt(targetRoot);

  QVERIFY(!source.move(paths, target, QString()));
  for (const QString &path : paths) {
    const bool inSource = QFileInfo::exists(sourceRoot.filePath(path));
    const bool inTarget = QFileInfo::exists(targetRoot.filePath(path));
    QVERIFY2(inSource != inTarget, qPrintable(path));
  }
}

void tst_FileStore::listOfAMissingFolderIsAnError() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u"empty"_s));
  const FileStore store = storeAt(root);

  const auto empty = store.list(u"empty"_s);
  QVERIFY2(empty, errorOf(empty).constData());
  QVERIFY(empty->isEmpty());
  QVERIFY(!store.list(u"missing"_s));
}

void tst_FileStore::moveOntoANameThatExistsKeepsBothNotes_data() {
  QTest::addColumn<bool>("sameRepository");
  QTest::addColumn<QString>("folder");
  QTest::newRow("inside one repository") << true << u"folder"_s;
  QTest::newRow("to another repository") << false << QString();
}

void tst_FileStore::moveOntoANameThatExistsKeepsBothNotes() {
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
  FileStore source = storeAt(sourceRoot);
  FileStore otherStore = storeAt(otherRoot);
  FileStore &target = sameRepository ? source : otherStore;

  const auto moved = source.move({u"Ideas.md"_s}, target, folder);
  QVERIFY2(moved, errorOf(moved).constData());
  QCOMPARE(*moved, QStringList{prefix + u"Ideas 2.md"_s});
  QCOMPARE(contentOf(targetRoot.filePath(prefix + u"Ideas.md"_s)), "kept\n"_ba);
  QCOMPARE(contentOf(targetRoot.filePath(prefix + u"Ideas 2.md"_s)),
           "moved\n"_ba);
}

void tst_FileStore::secondConflictCopyInOneSecondKeepsTheFirst() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "first\n"));
  FileStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(writeFile(root.filePath(u"Ideas.md"_s), "changed outside\n"));

  const auto first =
      store.save(u"Ideas.md"_s, encoded(u"one\n"_s), note->stamp);
  const auto second =
      store.save(u"Ideas.md"_s, encoded(u"two\n"_s), note->stamp);
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY2(second, errorOf(second).constData());
  const auto *firstCopy = std::get_if<ConflictCopy>(&*first);
  const auto *secondCopy = std::get_if<ConflictCopy>(&*second);
  QVERIFY(firstCopy && secondCopy);
  QCOMPARE(contentOf(root.filePath(firstCopy->path)), "one\n"_ba);
  QCOMPARE(contentOf(root.filePath(secondCopy->path)), "two\n"_ba);
}

void tst_FileStore::moveStopsAtAFolderThatCannotBeListed() {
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
  FileStore source = storeAt(sourceRoot);
  FileStore target = storeAt(targetRoot);

  QVERIFY(!source.move({u"Projects"_s}, target, QString()));
  QCOMPARE(contentOf(sourceRoot.filePath(u"Projects/Plan.md"_s)), "plan\n"_ba);
  QVERIFY(
      QFileInfo::exists(sourceRoot.filePath(u"Projects/Locked/Secret.md"_s)));
  QVERIFY(!QFileInfo::exists(targetRoot.filePath(u"Projects"_s)));
}

void tst_FileStore::saveAfterItsFolderWentAwayWritesAConflictCopy() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u"Projects"_s));
  QVERIFY(writeFile(root.filePath(u"Projects/Ideas.md"_s), "first\n"));
  FileStore store = storeAt(root);
  const auto note = store.read(u"Projects/Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(QDir(root.filePath(u"Projects"_s)).removeRecursively());

  const auto saved =
      store.save(u"Projects/Ideas.md"_s, encoded(u"edited\n"_s), note->stamp);
  QVERIFY2(saved, errorOf(saved).constData());
  const auto *copy = std::get_if<ConflictCopy>(&*saved);
  QVERIFY(copy);
  QCOMPARE(contentOf(root.filePath(copy->path)), "edited\n"_ba);
}

void tst_FileStore::longNameSaves() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  const QString name = QString(247, u'n') + u".md"_s;
  QVERIFY(writeFile(root.filePath(name), "old\n"));
  FileStore store = storeAt(root);
  const auto note = store.read(name);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved = store.save(name, encoded(u"new\n"_s), note->stamp);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root.filePath(name)), "new\n"_ba);
}

void tst_FileStore::conflictCopyOfALongNameKeepsTheText() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  const QString name = QString(247, u'n') + u".md"_s;
  QVERIFY(writeFile(root.filePath(name), "first\n"));
  FileStore store = storeAt(root);
  const auto note = store.read(name);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(writeFile(root.filePath(name), "changed outside\n"));

  const auto saved = store.save(name, encoded(u"edited\n"_s), note->stamp);
  QVERIFY2(saved, errorOf(saved).constData());
  const auto *copy = std::get_if<ConflictCopy>(&*saved);
  QVERIFY(copy);
  QCOMPARE_LE(copy->path.toUtf8().size(), 255);
  QCOMPARE(contentOf(root.filePath(copy->path)), "edited\n"_ba);
}

void tst_FileStore::longTitleGivesANameThatFits() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  FileStore store = storeAt(root);
  const QString title = QString(300, u't');

  const auto created = createNote(store, {.folder = QString(), .title = title},
                                  RepositoryProperties(), thursdayMorning());
  QVERIFY2(created, errorOf(created).constData());
  QCOMPARE_LE(created->toUtf8().size(), 255);
  QVERIFY(contentOf(root.filePath(*created)).startsWith("# " + title.toUtf8()));
}

void tst_FileStore::renameOntoAnotherNoteByCaseIsRefused() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath(u"note.md"_s), "lower\n"));
  if (QFileInfo::exists(root.filePath(u"NOTE.md"_s))) {
    QSKIP("The temporary folder ignores letter case.");
  }
  QVERIFY(writeFile(root.filePath(u"Note.md"_s), "upper\n"));
  FileStore store = storeAt(root);

  QVERIFY(!store.rename({.path = u"note.md"_s, .newName = u"Note"_s}));
  QCOMPARE(contentOf(root.filePath(u"note.md"_s)), "lower\n"_ba);
  QCOMPARE(contentOf(root.filePath(u"Note.md"_s)), "upper\n"_ba);
}

void tst_FileStore::copyIntoItselfIsRefused() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  const QString inner = root.filePath(u"Folder/Inner"_s);
  QVERIFY(QDir().mkpath(inner));
  QVERIFY(writeFile(inner + u"/a.md"_s, "# A\n"));
  // A copy that starts writes into the folder, which changes its time.
  QVERIFY(setModified(inner, thursdayMorning()));
  FileStore store = storeAt(root);

  const auto copied = store.copy({u"Folder"_s}, store, u"Folder/Inner"_s);
  const auto moved = store.move({u"Folder"_s}, store, u"Folder/Inner"_s);

  QVERIFY(!copied);
  QVERIFY(!moved);
  QCOMPARE(QFileInfo(inner).lastModified(), thursdayMorning());
}

void tst_FileStore::copyOfAFolderSkipsItsLinks() {
  const QTemporaryDir sourceRoot;
  const QTemporaryDir targetRoot;
  QVERIFY(sourceRoot.isValid() && targetRoot.isValid());
  QVERIFY(QDir(sourceRoot.path()).mkdir(u"Folder"_s));
  QVERIFY(writeFile(sourceRoot.filePath(u"Folder/a.md"_s), "a\n"));
  QVERIFY(QFile::link(u"."_s, sourceRoot.filePath(u"Folder/loop"_s)));
  const FileStore source = storeAt(sourceRoot);
  FileStore target = storeAt(targetRoot);

  const auto copied = source.copy({u"Folder"_s}, target, QString());
  QVERIFY2(copied, errorOf(copied).constData());
  QCOMPARE(
      QDir(targetRoot.filePath(u"Folder"_s))
          .entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System),
      QStringList{u"a.md"_s});
}

void tst_FileStore::bytesOfAnImageStay() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  const QByteArray png = "\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR\r\n"_ba;
  QVERIFY(writeFile(root.filePath(u"Photo.png"_s), png));
  FileStore store = storeAt(root);
  const auto image = store.read(u"Photo.png"_s);
  QVERIFY2(image, errorOf(image).constData());

  const auto saved = store.save(u"Photo.png"_s, image->bytes, image->stamp);

  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root.filePath(u"Photo.png"_s)), png);
}

void tst_FileStore::moveOfALinkToAnotherRepositoryKeepsIt() {
  const QTemporaryDir sourceRoot;
  const QTemporaryDir targetRoot;
  QVERIFY(sourceRoot.isValid() && targetRoot.isValid());
  QVERIFY(writeFile(sourceRoot.filePath(u"a.md"_s), "a\n"));
  QVERIFY(QFile::link(u"a.md"_s, sourceRoot.filePath(u"link.md"_s)));
  FileStore source = storeAt(sourceRoot);
  FileStore target = storeAt(targetRoot);

  const auto moved = source.move({u"link.md"_s}, target, QString());

  QVERIFY(!moved);
  QVERIFY2(moved.error().contains(u"link.md") &&
               moved.error().contains(u"symbolic link"),
           qPrintable(moved.error()));
  QVERIFY(QFileInfo(sourceRoot.filePath(u"link.md"_s)).isSymLink());
  QCOMPARE(filesIn(targetRoot), QStringList());
}

void tst_FileStore::moveOfAFolderWithALinkKeepsTheLink() {
  const QTemporaryDir sourceRoot;
  const QTemporaryDir targetRoot;
  QVERIFY(sourceRoot.isValid() && targetRoot.isValid());
  QVERIFY(QDir(sourceRoot.path()).mkdir(u"Folder"_s));
  QVERIFY(writeFile(sourceRoot.filePath(u"Folder/a.md"_s), "a\n"));
  QVERIFY(QFile::link(u"."_s, sourceRoot.filePath(u"Folder/loop"_s)));
  FileStore source = storeAt(sourceRoot);
  FileStore target = storeAt(targetRoot);

  const auto moved = source.move({u"Folder"_s}, target, QString());

  QVERIFY(!moved);
  QVERIFY2(moved.error().contains(u"Folder/loop") &&
               moved.error().contains(u"symbolic link"),
           qPrintable(moved.error()));
  QVERIFY(QFileInfo(sourceRoot.filePath(u"Folder/loop"_s)).isSymLink());
  QCOMPARE(contentOf(targetRoot.filePath(u"Folder/a.md"_s)), "a\n"_ba);
}

void tst_FileStore::createInAFolderThatCannotBeWrittenGivesTheReason() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u"Locked"_s));
  const PermissionChange locked(root.filePath(u"Locked"_s),
                                QFileDevice::ReadOwner | QFileDevice::ExeOwner);
  QVERIFY(locked.isSet());
  QFile probe(root.filePath(u"Locked/probe.md"_s));
  QVERIFY(!probe.open(QIODevice::WriteOnly | QIODevice::NewOnly));
  FileStore store = storeAt(root);

  const auto created = store.create(u"Locked"_s, u"Ideas.md"_s, "a\n");

  QVERIFY(!created);
  QVERIFY2(created.error().contains(probe.errorString()),
           qPrintable(created.error() + u" / "_s + probe.errorString()));
}

QTEST_GUILESS_MAIN(tst_FileStore)
#include "tst_filestore.moc"
