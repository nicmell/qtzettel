#include "documentindex.h"
#include "indexfixture.h"
#include "linkresolver.h"
#include "notemetadata.h"
#include "testhelpers.h"

#include <QTest>

using namespace Qt::StringLiterals;

namespace {

LinkResolver resolverOf(const QStringList &paths) {
  QList<LinkableDocument> notes;
  notes.reserve(paths.size());
  for (const QString &path : paths) {
    notes.append({.path = path, .noteId = {}, .isNote = true});
  }
  return LinkResolver(notes);
}

} // namespace

class tst_LinkResolver : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void targetWithoutExtensionResolves();
  void leadingSlashResolvesFromTheRoot();
  void relativeTargetResolvesFromTheNoteFolder();
  void noteIdResolves();
  void percentCodesResolve();
  void htmlEntitiesResolve();
  void schemeLinkIsNotANoteLink();
  void linkToAnExcludedFileIsInvalid();
  void sameNameTakesTheNearestNote_data();
  void sameNameTakesTheNearestNote();
  void headingMatchesByTextAndBySlug_data();
  void headingMatchesByTextAndBySlug();
  void backlinksHoldOnlyResolvedLinks();
  void dotsInANameAreNotAPath_data();
  void dotsInANameAreNotAPath();
  void hashInANoteNameResolves();
  void missingFolderIsInvalid();
  void emptyHeadingOpensTheNote_data();
  void emptyHeadingOpensTheNote();
  void linkWithNoExtensionNamesTheNote();
};

void tst_LinkResolver::init() { QTest::failOnWarning(); }

void tst_LinkResolver::targetWithoutExtensionResolves() {
  const LinkResolver resolver = resolverOf({u"Plans/Budget.md"_s});

  const ResolvedLink link =
      resolver.resolve({.target = u"Budget"_s, .notePath = u"Idea.md"_s});

  QCOMPARE(link.kind, LinkKind::Note);
  QCOMPARE(link.path, u"Plans/Budget.md"_s);
}

void tst_LinkResolver::leadingSlashResolvesFromTheRoot() {
  const LinkResolver resolver =
      resolverOf({u"Plans/Plans/Budget.md"_s, u"Plans/Budget.md"_s});

  const ResolvedLink link = resolver.resolve(
      {.target = u"/Plans/Budget"_s, .notePath = u"Plans/Idea.md"_s});

  QCOMPARE(link.path, u"Plans/Budget.md"_s);
}

void tst_LinkResolver::relativeTargetResolvesFromTheNoteFolder() {
  const LinkResolver resolver =
      resolverOf({u"Budget.md"_s, u"Plans/Budget.md"_s});

  const ResolvedLink link = resolver.resolve(
      {.target = u"../Budget.md"_s, .notePath = u"Plans/2026/Idea.md"_s});

  QCOMPARE(link.path, u"Plans/Budget.md"_s);
}

void tst_LinkResolver::noteIdResolves() {
  const LinkResolver resolver({{.path = u"20260305 Budget.md"_s,
                                .noteId = u"20260305"_s,
                                .isNote = true}});

  const ResolvedLink link =
      resolver.resolve({.target = u"20260305"_s, .notePath = u"Idea.md"_s});

  QCOMPARE(link.kind, LinkKind::Note);
  QCOMPARE(link.path, u"20260305 Budget.md"_s);
}

void tst_LinkResolver::percentCodesResolve() {
  const LinkResolver resolver = resolverOf({u"My note.md"_s});

  const ResolvedLink link =
      resolver.resolve({.target = u"My%20note.md"_s, .notePath = u"Idea.md"_s});

  QCOMPARE(link.path, u"My note.md"_s);
}

void tst_LinkResolver::htmlEntitiesResolve() {
  const LinkResolver resolver = resolverOf({u"Tom & Jerry.md"_s});

  const ResolvedLink link = resolver.resolve(
      {.target = u"Tom &amp; Jerry.md"_s, .notePath = u"Idea.md"_s});

  QCOMPARE(link.path, u"Tom & Jerry.md"_s);
}

void tst_LinkResolver::schemeLinkIsNotANoteLink() {
  const LinkResolver resolver = resolverOf({u"open.md"_s});

  const ResolvedLink link = resolver.resolve(
      {.target = u"obsidian://open"_s, .notePath = u"Idea.md"_s});

  QCOMPARE(link.kind, LinkKind::Outside);
}

void tst_LinkResolver::linkToAnExcludedFileIsInvalid() {
  const IndexFixture repository;
  QVERIFY(repository.isValid());
  QVERIFY(repository.put(u"archive/Old.md"_s, "# Old\n"));
  QVERIFY(repository.put(u"Next.md"_s, "# Next\n"));
  QVERIFY(repository.put(u"Plan.md"_s, "See [[Old]] and [[Next]]\n"));
  QVERIFY(repository.put(u".qtzettel/config.json"_s,
                         R"({"excluded_paths": ["/archive/"]})"));
  const auto index = repository.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto resolver = index->linkResolver();

  QVERIFY2(resolver, errorOf(resolver).constData());
  QCOMPARE(
      resolver->resolve({.target = u"Old"_s, .notePath = u"Plan.md"_s}).kind,
      LinkKind::Invalid);
  QCOMPARE(
      resolver->resolve({.target = u"Next"_s, .notePath = u"Plan.md"_s}).kind,
      LinkKind::Note);
}

void tst_LinkResolver::sameNameTakesTheNearestNote_data() {
  QTest::addColumn<QString>("notePath");
  QTest::addColumn<QString>("target");
  QTest::newRow("folder of the note")
      << u"Plans/Idea.md"_s << u"Plans/Budget.md"_s;
  QTest::newRow("shortest path") << u"Other/Idea.md"_s << u"Budget.md"_s;
}

void tst_LinkResolver::sameNameTakesTheNearestNote() {
  QFETCH(QString, notePath);
  QFETCH(QString, target);
  const LinkResolver resolver = resolverOf(
      {u"Archive/2025/Budget.md"_s, u"Plans/Budget.md"_s, u"Budget.md"_s});

  const ResolvedLink link =
      resolver.resolve({.target = u"Budget"_s, .notePath = notePath});

  QCOMPARE(link.path, target);
}

void tst_LinkResolver::headingMatchesByTextAndBySlug_data() {
  QTest::addColumn<QString>("target");
  QTest::newRow("text") << u"Budget#My Heading"_s;
  QTest::newRow("slug") << u"Budget#my-heading"_s;
}

void tst_LinkResolver::headingMatchesByTextAndBySlug() {
  QFETCH(QString, target);
  const LinkResolver resolver = resolverOf({u"Budget.md"_s});
  const QList<NoteHeading> headings{
      {.level = 1, .text = u"Budget"_s, .slug = u"budget"_s, .line = 0},
      {.level = 2, .text = u"My Heading"_s, .slug = u"my-heading"_s, .line = 4},
  };

  const ResolvedLink link =
      resolver.resolve({.target = target, .notePath = u"Idea.md"_s});
  const std::optional<NoteHeading> heading =
      findHeading(headings, link.fragment);

  QCOMPARE(link.kind, LinkKind::Note);
  QCOMPARE(link.path, u"Budget.md"_s);
  QVERIFY(heading);
  QCOMPARE(heading->line, 4);
}

void tst_LinkResolver::backlinksHoldOnlyResolvedLinks() {
  const IndexFixture repository;
  QVERIFY(repository.isValid());
  QVERIFY(repository.put(u"Budget.md"_s, "# Budget\n"));
  QVERIFY(repository.put(u"a.md"_s, "See [[Budget]]\n"));
  QVERIFY(repository.put(u"b.md"_s, "See [[Budget 2]]\n"));
  QVERIFY(repository.put(u"c.md"_s, "See [it](Missing/Budget.md)\n"));
  const auto index = repository.scannedIndex();
  QVERIFY2(index, errorOf(index).constData());

  const auto backlinks = index->backlinks(u"Budget.md"_s);

  QVERIFY2(backlinks, errorOf(backlinks).constData());
  QCOMPARE(backlinks->size(), 1);
  QCOMPARE(backlinks->value(0).path, u"a.md"_s);
}

void tst_LinkResolver::dotsInANameAreNotAPath_data() {
  QTest::addColumn<QString>("name");
  QTest::newRow("ellipsis") << u"Wait... what"_s;
  QTest::newRow("range") << u"v1..v2"_s;
}

void tst_LinkResolver::dotsInANameAreNotAPath() {
  QFETCH(QString, name);
  const LinkResolver resolver = resolverOf({u"Notes/"_s + name + u".md"_s});

  const ResolvedLink link =
      resolver.resolve({.target = name, .notePath = u"Idea.md"_s});

  QCOMPARE(link.kind, LinkKind::Note);
  QCOMPARE(link.path, u"Notes/"_s + name + u".md"_s);
}

void tst_LinkResolver::hashInANoteNameResolves() {
  const LinkResolver resolver = resolverOf({u"C# basics.md"_s});

  const ResolvedLink link =
      resolver.resolve({.target = u"C# basics"_s, .notePath = u"Idea.md"_s});

  QCOMPARE(link.kind, LinkKind::Note);
  QCOMPARE(link.path, u"C# basics.md"_s);
  QCOMPARE(link.fragment, QString());
}

void tst_LinkResolver::missingFolderIsInvalid() {
  const LinkResolver resolver = resolverOf({u"Plans/2026/Budget.md"_s});

  const ResolvedLink missing =
      resolver.resolve({.target = u"Nowhere/"_s, .notePath = u"Idea.md"_s});
  const ResolvedLink folder =
      resolver.resolve({.target = u"Plans/"_s, .notePath = u"Idea.md"_s});

  QCOMPARE(missing.kind, LinkKind::Invalid);
  QCOMPARE(folder.kind, LinkKind::Folder);
  QCOMPARE(folder.path, u"Plans"_s);
}

void tst_LinkResolver::emptyHeadingOpensTheNote_data() {
  QTest::addColumn<QString>("target");
  QTest::addColumn<LinkKind>("kind");
  QTest::addColumn<QString>("path");
  QTest::newRow("note with an empty heading")
      << u"Budget#"_s << LinkKind::Note << u"Budget.md"_s;
  QTest::newRow("empty target and heading")
      << u"#"_s << LinkKind::Invalid << QString();
}

void tst_LinkResolver::emptyHeadingOpensTheNote() {
  QFETCH(QString, target);
  QFETCH(LinkKind, kind);
  QFETCH(QString, path);
  const LinkResolver resolver = resolverOf({u"Budget.md"_s});

  const ResolvedLink link =
      resolver.resolve({.target = target, .notePath = u"Idea.md"_s});

  QCOMPARE(link.kind, kind);
  QCOMPARE(link.path, path);
  QCOMPARE(link.fragment, QString());
}

void tst_LinkResolver::linkWithNoExtensionNamesTheNote() {
  const LinkResolver resolver(
      {{.path = u"budget.csv"_s, .noteId = {}, .isNote = false},
       {.path = u"budget.md"_s, .noteId = {}, .isNote = true}});

  const ResolvedLink note =
      resolver.resolve({.target = u"budget"_s, .notePath = u"Idea.md"_s});
  const ResolvedLink table =
      resolver.resolve({.target = u"budget.csv"_s, .notePath = u"Idea.md"_s});

  QCOMPARE(note.path, u"budget.md"_s);
  QCOMPARE(table.path, u"budget.csv"_s);
}

QTEST_GUILESS_MAIN(tst_LinkResolver)
#include "tst_linkresolver.moc"
