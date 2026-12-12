#include "repositoryconfig.h"
#include "testhelpers.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

QJsonObject objectIn(const QString &path) {
  return QJsonDocument::fromJson(contentOf(path)).object();
}

} // namespace

class tst_RepositoryConfig : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void folderPatternExcludesItsContent();
  void questionMarkMatchesOneCharacter();
  void starMatchesAnyRun();
  void uidRegexGivesTheNoteId();
  void brokenRegexGivesNoIdAndNoCrash();
  void unknownKeysSurviveASave();
  void saveKeepsAChangeFromOutside();
  void saveRefusesAFileThatIsNotJson();
  void emptyFileIsAnEmptyConfiguration();
  void patternOutsideTheBmpMatches();
  void patternThatCannotCompileMatchesNothing();
  void emptyPatternHidesNothing();
  void bracketInAPatternIsLiteral_data();
  void bracketInAPatternIsLiteral();
  void excludedTagMatchesAnotherUnicodeForm();
  void noteInAnExcludedFolderIsExcluded();
};

void tst_RepositoryConfig::init() { QTest::failOnWarning(); }

void tst_RepositoryConfig::folderPatternExcludesItsContent() {
  RepositoryConfig config;
  config.setExcludedPaths({u"/archive/"_s});

  QVERIFY(config.isExcluded(u"archive"));
  QVERIFY(config.isExcluded(u"archive/2025/Old.md"));
}

void tst_RepositoryConfig::questionMarkMatchesOneCharacter() {
  RepositoryConfig config;
  config.setExcludedPaths({u"/draft-?.md"_s});

  QVERIFY(config.isExcluded(u"draft-1.md"));
  QVERIFY(!config.isExcluded(u"draft-10.md"));
}

void tst_RepositoryConfig::starMatchesAnyRun() {
  RepositoryConfig config;
  config.setExcludedPaths({u"/*.tmp"_s});

  QVERIFY(config.isExcluded(u"a.tmp"));
  QVERIFY(config.isExcluded(u"folder/b.tmp"));
}

void tst_RepositoryConfig::uidRegexGivesTheNoteId() {
  RepositoryConfig config;
  config.setUidRegex(u"^\\d{8}"_s);

  QCOMPARE(config.noteId(u"20260305 Budget.md"), u"20260305"_s);
}

void tst_RepositoryConfig::brokenRegexGivesNoIdAndNoCrash() {
  RepositoryConfig config;
  config.setUidRegex(u"^(\\d{8}"_s);

  QCOMPARE(config.noteId(u"20260305 Budget.md"), QString());
}

void tst_RepositoryConfig::unknownKeysSurviveASave() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u".qtzettel"_s));
  const QString path = root.filePath(u".qtzettel/config.json"_s);
  QVERIFY(writeFile(path, R"({"future_key": {"on": true}})"));
  const QUrl url = QUrl::fromLocalFile(root.path());
  auto config = RepositoryConfig::load(url);
  QVERIFY2(config, errorOf(config).constData());

  config->setExcludedTags({u"draft"_s});
  const auto saved = config->save(url);
  QVERIFY2(saved, errorOf(saved).constData());
  const QJsonObject object = objectIn(path);
  QVERIFY(object.value(u"future_key"_s).toObject().value(u"on"_s).toBool());
  QCOMPARE(object.value(u"excluded_tags"_s).toVariant().toStringList(),
           QStringList{u"draft"_s});
}

void tst_RepositoryConfig::saveKeepsAChangeFromOutside() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u".qtzettel"_s));
  const QString path = root.filePath(u".qtzettel/config.json"_s);
  QVERIFY(writeFile(path, R"({"uid_regex": "^\\d{8}"})"));
  const QUrl url = QUrl::fromLocalFile(root.path());
  auto config = RepositoryConfig::load(url);
  QVERIFY2(config, errorOf(config).constData());
  QVERIFY(writeFile(
      path, R"({"uid_regex": "^\\d{12}", "excluded_paths": ["/archive/"]})"));

  config->setExcludedTags({u"draft"_s});
  const auto saved = config->save(url);
  QVERIFY2(saved, errorOf(saved).constData());
  const QJsonObject object = objectIn(path);
  QCOMPARE(object.value(u"uid_regex"_s).toString(), u"^\\d{12}"_s);
  QCOMPARE(object.value(u"excluded_paths"_s).toVariant().toStringList(),
           QStringList{u"/archive/"_s});
  QCOMPARE(object.value(u"excluded_tags"_s).toVariant().toStringList(),
           QStringList{u"draft"_s});
  QCOMPARE(config->noteId(u"202603050915 Plan.md"), u"202603050915"_s);
  QVERIFY(config->isExcluded(u"archive/Old.md"));
}

void tst_RepositoryConfig::saveRefusesAFileThatIsNotJson() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u".qtzettel"_s));
  const QString path = root.filePath(u".qtzettel/config.json"_s);
  QVERIFY(writeFile(path, R"({"mount": "Notes"})"));
  const QUrl url = QUrl::fromLocalFile(root.path());
  auto config = RepositoryConfig::load(url);
  QVERIFY2(config, errorOf(config).constData());
  const QByteArray conflict = "<<<<<<< HEAD\n"
                              "{\"mount\": \"Notes\"}\n"
                              "=======\n"
                              "{\"mount\": \"Docs\"}\n"
                              ">>>>>>> origin/main\n";
  QVERIFY(writeFile(path, conflict));

  config->setExcludedTags({u"draft"_s});
  QVERIFY(!config->save(url));
  QCOMPARE(contentOf(path), conflict);
}

void tst_RepositoryConfig::emptyFileIsAnEmptyConfiguration() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u".qtzettel"_s));
  QVERIFY(writeFile(root.filePath(u".qtzettel/config.json"_s), ""));

  const auto config = RepositoryConfig::load(QUrl::fromLocalFile(root.path()));
  QVERIFY2(config, errorOf(config).constData());
}

void tst_RepositoryConfig::patternOutsideTheBmpMatches() {
  RepositoryConfig config;
  config.setExcludedPaths({u"/\U0001F4C1 Archive/"_s});

  QVERIFY(config.isExcluded(u"\U0001F4C1 Archive/Old.md"));
}

void tst_RepositoryConfig::patternThatCannotCompileMatchesNothing() {
  RepositoryConfig config;
  config.setExcludedPaths({u"/a"_s + QChar(0xD83D) + u"b.md"_s});

  QVERIFY(!config.isExcluded(u"a.md"));
}

void tst_RepositoryConfig::emptyPatternHidesNothing() {
  RepositoryConfig config;
  config.setExcludedPaths({u"/archive/"_s, QString()});

  QVERIFY(!config.isExcluded(u"Ideas.md"));
}

void tst_RepositoryConfig::bracketInAPatternIsLiteral_data() {
  QTest::addColumn<QString>("pattern");
  QTest::addColumn<QString>("path");
  QTest::newRow("brackets around a name")
      << u"/[Archive]/"_s << u"[Archive]/Old.md"_s;
  QTest::newRow("bracket with no end")
      << u"/notes [old/"_s << u"notes [old/a.md"_s;
}

void tst_RepositoryConfig::bracketInAPatternIsLiteral() {
  QFETCH(QString, pattern);
  QFETCH(QString, path);
  RepositoryConfig config;
  config.setExcludedPaths({pattern});

  QVERIFY(config.isExcluded(path));
}

void tst_RepositoryConfig::excludedTagMatchesAnotherUnicodeForm() {
  RepositoryConfig config;
  config.setExcludedTags({u"Caf\u00e9"_s});

  QVERIFY(config.isExcludedTag(u"cafe\u0301"));
}

void tst_RepositoryConfig::noteInAnExcludedFolderIsExcluded() {
  RepositoryConfig config;
  config.setExcludedPaths({u"Archive"_s});

  QVERIFY(config.isExcluded(u"Archive/2025/Old.md"));
  QVERIFY(!config.isExcluded(u"Archived/Old.md"));
}

QTEST_GUILESS_MAIN(tst_RepositoryConfig)
#include "tst_repositoryconfig.moc"
