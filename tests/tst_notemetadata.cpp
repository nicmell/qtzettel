#include "notemetadata.h"
#include "repository.h"
#include "repositoryconfig.h"
#include "testhelpers.h"

#include <QDate>
#include <QDateTime>
#include <QTest>
#include <QTime>

using namespace Qt::StringLiterals;

namespace {

NoteMetadata metadataOf(const QString &text,
                        TitleSource titleSource = TitleSource::Default,
                        const RepositoryConfig &config = {}) {
  return readMetadata(
      {.fileName = u"Note.md"_s, .modified = thursdayMorning(), .text = text},
      config, titleSource);
}

QStringList displaysOf(const QList<NoteName> &names) {
  QStringList displays;
  displays.reserve(names.size());
  for (const NoteName &name : names) {
    displays.append(name.display);
  }
  return displays;
}

// `count` words: word1 word2 ...
QStringList someWords(int count) {
  QStringList words;
  words.reserve(count);
  for (int number = 1; number <= count; ++number) {
    words.append(u"word"_s + QString::number(number));
  }
  return words;
}

} // namespace

class tst_NoteMetadata : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void frontmatterTitleWinsOverTheHeading();
  void titleFollowsTheTitleSource_data();
  void titleFollowsTheTitleSource();
  void dateWithSeparatorsIsIgnored();
  void sixDigitsAreYearAndMonth();
  void previewOf51WordsEndsWithAnEllipsis();
  void previewOf50WordsHasNoEllipsis();
  void previewLeavesOutTheHeadingOfTheTitle();
  void slugHasOneHyphenForEachSymbol();
  void commaStringGivesSeveralTags();
  void excludedTagIsDropped_data();
  void excludedTagIsDropped();
};

void tst_NoteMetadata::init() { QTest::failOnWarning(); }

void tst_NoteMetadata::frontmatterTitleWinsOverTheHeading() {
  QCOMPARE(metadataOf(u"---\ntitle: Plan\n---\n# Budget\n"_s).title, u"Plan"_s);
}

void tst_NoteMetadata::titleFollowsTheTitleSource_data() {
  QTest::addColumn<QString>("text");
  QTest::addColumn<TitleSource>("titleSource");
  QTest::addColumn<QString>("title");
  const QString text = u"---\ntitle: Plan\n---\n\nCosts *now*\n\n# Budget\n"_s;
  QTest::newRow("frontmatter") << text << TitleSource::Frontmatter << u"Plan"_s;
  QTest::newRow("first heading")
      << text << TitleSource::FirstHeading << u"Budget"_s;
  QTest::newRow("file name") << text << TitleSource::FileName << u"Note"_s;
  QTest::newRow("first line")
      << text << TitleSource::FirstLine << u"Costs *now*"_s;
  QTest::newRow("first line with a heading marker")
      << u"## Costs\n\nText\n"_s << TitleSource::FirstLine << u"Costs"_s;
}

void tst_NoteMetadata::titleFollowsTheTitleSource() {
  QFETCH(QString, text);
  QFETCH(TitleSource, titleSource);
  QFETCH(QString, title);

  QCOMPARE(metadataOf(text, titleSource).title, title);
}

void tst_NoteMetadata::dateWithSeparatorsIsIgnored() {
  QCOMPARE(metadataOf(u"---\ndate: 2025-12-24 18:30\n---\nText\n"_s).created,
           thursdayMorning());
}

void tst_NoteMetadata::sixDigitsAreYearAndMonth() {
  QCOMPARE(metadataOf(u"---\ndate: 202512\n---\nText\n"_s).created,
           QDateTime(QDate(2025, 12, 1), QTime(0, 0)));
}

void tst_NoteMetadata::previewOf51WordsEndsWithAnEllipsis() {
  const QStringList words = someWords(51);

  QCOMPARE(metadataOf(words.join(u' ')).preview,
           words.first(50).join(u' ') + u'\u2026');
}

void tst_NoteMetadata::previewOf50WordsHasNoEllipsis() {
  const QStringList words = someWords(50);

  QCOMPARE(metadataOf(words.join(u' ') + u"\n"_s).preview, words.join(u' '));
}

void tst_NoteMetadata::previewLeavesOutTheHeadingOfTheTitle() {
  QCOMPARE(metadataOf(u"# Budget\n\nRent and food.\n"_s).preview,
           u"Rent and food."_s);
}

void tst_NoteMetadata::slugHasOneHyphenForEachSymbol() {
  const NoteMetadata metadata = metadataOf(u"# A & B\n"_s);

  QCOMPARE(metadata.headings.value(0).slug, u"a---b"_s);
}

void tst_NoteMetadata::commaStringGivesSeveralTags() {
  const NoteMetadata metadata =
      metadataOf(u"---\ntags: travel, food\n---\nText\n"_s);

  QCOMPARE(displaysOf(metadata.tags), (QStringList{u"travel"_s, u"food"_s}));
}

void tst_NoteMetadata::excludedTagIsDropped_data() {
  QTest::addColumn<QString>("text");
  QTest::newRow("list and text")
      << u"---\ntags: [Draft]\n---\n#draft #idea\n"_s;
  QTest::newRow("tags with a comma") << u"---\ntags: idea, draft\n---\n"_s;
  QTest::newRow("keywords with a comma")
      << u"---\nkeywords: idea, draft\n---\n"_s;
}

void tst_NoteMetadata::excludedTagIsDropped() {
  QFETCH(QString, text);
  RepositoryConfig config;
  config.setExcludedTags({u"draft"_s});

  const NoteMetadata metadata = metadataOf(text, TitleSource::Default, config);

  QCOMPARE(displaysOf(metadata.tags), QStringList{u"idea"_s});
}

QTEST_GUILESS_MAIN(tst_NoteMetadata)
#include "tst_notemetadata.moc"
