#include "repositoryconfig.h"
#include "testhelpers.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class tst_RepositoryConfig : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void folderPatternExcludesItsContent();
  void questionMarkMatchesOneCharacter();
  void starMatchesAnyRun();
  void quotedPatternKeepsItsComma();
  void uidRegexGivesTheNoteId();
  void brokenRegexGivesNoIdAndNoCrash();
  void unknownLinesSurviveASave();
  void saveKeepsAChangeFromOutside();
  void saveRefusesAFileThatIsNotUtf8();
  void settersKeepOnlyWhatTheFileCanHold_data();
  void settersKeepOnlyWhatTheFileCanHold();
  void patternOutsideTheBmpMatches();
  void patternThatCannotCompileMatchesNothing();
};

void tst_RepositoryConfig::init() { QTest::failOnWarning(); }

void tst_RepositoryConfig::folderPatternExcludesItsContent() {
  const RepositoryConfig config =
      RepositoryConfig::parse(u"excluded_paths = /archive/\n");

  QVERIFY(config.isExcluded(u"archive"));
  QVERIFY(config.isExcluded(u"archive/2025/Old.md"));
}

void tst_RepositoryConfig::questionMarkMatchesOneCharacter() {
  const RepositoryConfig config =
      RepositoryConfig::parse(u"excluded_paths = /draft-?.md\n");

  QVERIFY(config.isExcluded(u"draft-1.md"));
  QVERIFY(!config.isExcluded(u"draft-10.md"));
}

void tst_RepositoryConfig::starMatchesAnyRun() {
  const RepositoryConfig config =
      RepositoryConfig::parse(u"excluded_paths = /*.tmp\n");

  QVERIFY(config.isExcluded(u"a.tmp"));
  QVERIFY(config.isExcluded(u"folder/b.tmp"));
}

void tst_RepositoryConfig::quotedPatternKeepsItsComma() {
  const RepositoryConfig config =
      RepositoryConfig::parse(u"excluded_paths = \"/Plans, old.md\",/c.md\n");

  QVERIFY(config.isExcluded(u"Plans, old.md"));
  QVERIFY(config.isExcluded(u"c.md"));
}

void tst_RepositoryConfig::uidRegexGivesTheNoteId() {
  const RepositoryConfig config =
      RepositoryConfig::parse(u"uid_regex = ^\\d{8}\n");

  QCOMPARE(config.noteId(u"20260305 Budget.md"), u"20260305"_s);
}

void tst_RepositoryConfig::brokenRegexGivesNoIdAndNoCrash() {
  const RepositoryConfig config =
      RepositoryConfig::parse(u"uid_regex = ^(\\d{8}\n");

  QCOMPARE(config.noteId(u"20260305 Budget.md"), QString());
}

void tst_RepositoryConfig::unknownLinesSurviveASave() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u".qtzettel"_s));
  QFile file(root.filePath(u".qtzettel/config"_s));
  QVERIFY(file.open(QIODevice::WriteOnly));
  QVERIFY(file.write("# Shared by all devices\n"
                     "future_key = on\n"
                     "uid_regex = ^\\d{8}\n") > 0);
  file.close();
  const QUrl url = QUrl::fromLocalFile(root.path());
  auto config = RepositoryConfig::load(url);
  QVERIFY2(config, errorOf(config).constData());

  QVERIFY(config->setExcludedTags({u"draft"_s}));
  const auto saved = config->save(url);
  QVERIFY2(saved, errorOf(saved).constData());
  QVERIFY(file.open(QIODevice::ReadOnly));
  const QByteArray text = file.readAll();
  QVERIFY2(text.contains("# Shared by all devices\n"), text.constData());
  QVERIFY2(text.contains("future_key = on\n"), text.constData());
  QVERIFY2(text.contains("excluded_tags = draft\n"), text.constData());
}

void tst_RepositoryConfig::saveKeepsAChangeFromOutside() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u".qtzettel"_s));
  const QString path = root.filePath(u".qtzettel/config"_s);
  QVERIFY(writeFile(path, "uid_regex = ^\\d{8}\n"));
  const QUrl url = QUrl::fromLocalFile(root.path());
  auto config = RepositoryConfig::load(url);
  QVERIFY2(config, errorOf(config).constData());
  QVERIFY(writeFile(path, "uid_regex = ^\\d{12}\nmount = Notes\n"));

  QVERIFY(config->setExcludedTags({u"draft"_s}));
  const auto saved = config->save(url);
  QVERIFY2(saved, errorOf(saved).constData());
  const QByteArray text = contentOf(path);
  QVERIFY2(text.contains("uid_regex = ^\\d{12}\n"), text.constData());
  QVERIFY2(text.contains("mount = Notes\n"), text.constData());
  QVERIFY2(text.contains("excluded_tags = draft\n"), text.constData());
}

void tst_RepositoryConfig::saveRefusesAFileThatIsNotUtf8() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u".qtzettel"_s));
  const QString path = root.filePath(u".qtzettel/config"_s);
  const QByteArray latin1 = "# Caf\xe9 notes\nmount = Notes\n";
  QVERIFY(writeFile(path, latin1));
  const QUrl url = QUrl::fromLocalFile(root.path());
  auto config = RepositoryConfig::load(url);
  QVERIFY2(config, errorOf(config).constData());

  QVERIFY(config->setExcludedTags({u"draft"_s}));
  QVERIFY(!config->save(url));
  QCOMPARE(contentOf(path), latin1);
}

void tst_RepositoryConfig::settersKeepOnlyWhatTheFileCanHold_data() {
  QTest::addColumn<QString>("uidRegex");
  QTest::addColumn<QStringList>("excludedPaths");
  QTest::newRow("quote and comma in an item")
      << QString() << QStringList{u"/Plans \"old, new.md"_s};
  QTest::newRow("line break in a value")
      << u"^\\d+\nmount = x"_s << QStringList();
  QTest::newRow("empty item") << QString() << QStringList{u"/a"_s, QString()};
  QTest::newRow("space around a value") << u" ^\\d+ "_s << QStringList();
}

void tst_RepositoryConfig::settersKeepOnlyWhatTheFileCanHold() {
  QFETCH(QString, uidRegex);
  QFETCH(QStringList, excludedPaths);
  RepositoryConfig config;

  const bool uidRegexSet = config.setUidRegex(uidRegex).has_value();
  const bool excludedPathsSet =
      config.setExcludedPaths(excludedPaths).has_value();
  QVERIFY(!uidRegexSet || !excludedPathsSet);
  const RepositoryConfig reparsed = RepositoryConfig::parse(config.text());
  QCOMPARE(reparsed.uidRegex(), config.uidRegex());
  QCOMPARE(reparsed.mount(), config.mount());
  QCOMPARE(reparsed.excludedPaths(), config.excludedPaths());
}

void tst_RepositoryConfig::patternOutsideTheBmpMatches() {
  const RepositoryConfig config =
      RepositoryConfig::parse(u"excluded_paths = /\U0001F4C1 Archive/\n");

  QVERIFY(config.isExcluded(u"\U0001F4C1 Archive/Old.md"));
}

void tst_RepositoryConfig::patternThatCannotCompileMatchesNothing() {
  const RepositoryConfig config = RepositoryConfig::parse(
      u"excluded_paths = /a"_s + QChar(0xD83D) + u"b.md\n"_s);

  QVERIFY(!config.isExcluded(u"a.md"));
}

QTEST_GUILESS_MAIN(tst_RepositoryConfig)
#include "tst_repositoryconfig.moc"
