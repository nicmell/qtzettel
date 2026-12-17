#include "appconfiguration.h"
#include "appdata.h"
#include "notedocumentmodel.h"
#include "noteformats.h"
#include "notesession.h"
#include "richtextwriter.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModelTester>
#include <QClipboard>
#include <QColor>
#include <QFileInfo>
#include <QGuiApplication>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QTest>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextFragment>
#include <QUrl>
#include <QVariant>

#include <optional>

using namespace Qt::StringLiterals;

namespace {

// A workspace on a data folder, and the rows of its open note.
class Viewer {
public:
  explicit Viewer(const AppData &data)
      : m_workspace(data.path(), noteFormats(), thursdayMorning),
        m_configuration(data.configurationPath()) {
    m_rows.setConfiguration(&m_configuration);
    m_session.setWorkspace(&m_workspace);
    m_rows.setSession(&m_session);
  }

  NoteDocumentModel &rows() { return m_rows; }

  // Opens the note at `path` of the start repository, and waits for it.
  [[nodiscard]] bool open(const QString &path) {
    if (!QTest::qWaitFor(
            [this] { return !m_workspace.repositoryId().isEmpty(); })) {
      return false;
    }
    m_workspace.setDocumentPath(path);
    return QTest::qWaitFor([this, &path] { return m_session.path() == path; });
  }

  [[nodiscard]] QVariant at(int row, int role) const {
    return m_rows.data(m_rows.index(row), role);
  }

private:
  Workspace m_workspace;
  AppConfiguration m_configuration;
  NoteSession m_session;
  NoteDocumentModel m_rows;
  QAbstractItemModelTester m_tester{&m_rows};
};

// The text that the rich text engine of Qt shows for `html`.
QString shownText(const QString &html) {
  QTextDocument document;
  document.setHtml(html);
  return document.toPlainText();
}

// The format of the first piece of `document` that shows `part`.
QTextCharFormat formatOf(const QTextDocument &document, QStringView part) {
  for (QTextBlock block = document.begin(); block.isValid();
       block = block.next()) {
    for (auto piece = block.begin(); !piece.atEnd(); ++piece) {
      if (piece.fragment().text().contains(part)) {
        return piece.fragment().charFormat();
      }
    }
  }
  return {};
}

} // namespace

class tst_NoteDocumentModel : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void noteTextIsEscaped();
  void imageWithAnUpperCaseExtensionResolves();
  void nestedItemKeepsItsDepth();
  void singleLineBreakShowsAsASpace();
  void hiddenSpoilerHasOneColor();
  void spoilerAfterAnAltTextCopiesItsOwnText();
  void spoilerInALinkIsHidden();
  void invalidLinkHasItsOwnColor();
  void rowKnowsItsSourceLine();
};

void tst_NoteDocumentModel::init() { QTest::failOnWarning(); }

void tst_NoteDocumentModel::noteTextIsEscaped() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "`<b>x</b>`\n"));
  Viewer viewer(data);

  QVERIFY(viewer.open(u"note.md"_s));

  QCOMPARE(viewer.rows().rowCount(), 1);
  QCOMPARE(shownText(viewer.at(0, NoteDocumentModel::TextRole).toString()),
           u"<b>x</b>"_s);
}

void tst_NoteDocumentModel::imageWithAnUpperCaseExtensionResolves() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"img/a.png"_s, "png"));
  QVERIFY(data.put(*repository, u"Journal/note.md"_s, "![A](/img/a.PNG)\n"));
  Viewer viewer(data);

  QVERIFY(viewer.open(u"Journal/note.md"_s));

  QCOMPARE(viewer.rows().rowCount(), 1);
  const QString file =
      viewer.at(0, NoteDocumentModel::SourceRole).toUrl().toLocalFile();
  QCOMPARE(QFileInfo(file).fileName(), u"a.png"_s);
  QCOMPARE(contentOf(file), "png"_ba);
}

void tst_NoteDocumentModel::nestedItemKeepsItsDepth() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "- first\n  - second\n"));
  Viewer viewer(data);

  QVERIFY(viewer.open(u"note.md"_s));

  QCOMPARE(columnOf(viewer.rows(), NoteDocumentModel::ListDepthRole),
           (QStringList{u"1"_s, u"2"_s}));
}

void tst_NoteDocumentModel::singleLineBreakShowsAsASpace() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "one\ntwo\n"));
  Viewer viewer(data);

  QVERIFY(viewer.open(u"note.md"_s));

  QCOMPARE(viewer.rows().rowCount(), 1);
  QCOMPARE(shownText(viewer.at(0, NoteDocumentModel::TextRole).toString()),
           u"one two"_s);
}

void tst_NoteDocumentModel::hiddenSpoilerHasOneColor() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "A ||secret|| word\n"));
  Viewer viewer(data);
  viewer.rows().setSpoilerColor(QColor(Qt::gray));

  QVERIFY(viewer.open(u"note.md"_s));

  QCOMPARE(viewer.rows().rowCount(), 1);
  QTextDocument shown;
  shown.setHtml(viewer.at(0, NoteDocumentModel::TextRole).toString());
  const QTextCharFormat format = formatOf(shown, u"secret");
  QVERIFY(format.hasProperty(QTextFormat::ForegroundBrush));
  QCOMPARE(format.foreground().color(), format.background().color());
}

void tst_NoteDocumentModel::spoilerAfterAnAltTextCopiesItsOwnText() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "![||x||](a.png) and ||y||\n"));
  Viewer viewer(data);
  QVERIFY(viewer.open(u"note.md"_s));
  QTextDocument shown;
  shown.setHtml(viewer.at(0, NoteDocumentModel::TextRole).toString());
  const std::optional<ViewerLink> link =
      viewerLinkOf(formatOf(shown, u"y").anchorHref());
  QVERIFY(link);

  viewer.rows().copySpoiler(link->value.toInt());

  QCOMPARE(QGuiApplication::clipboard()->text(), u"y"_s);
}

void tst_NoteDocumentModel::spoilerInALinkIsHidden() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s,
                   "[||secret||](https://example.com)\n"));
  Viewer viewer(data);
  viewer.rows().setLinkColor(QColor(Qt::blue));
  viewer.rows().setSpoilerColor(QColor(Qt::gray));

  QVERIFY(viewer.open(u"note.md"_s));

  QTextDocument shown;
  shown.setHtml(viewer.at(0, NoteDocumentModel::TextRole).toString());
  const QTextCharFormat format = formatOf(shown, u"secret");
  QCOMPARE(format.foreground().color(), QColor(Qt::gray));
  QCOMPARE(format.background().color(), QColor(Qt::gray));
}

void tst_NoteDocumentModel::invalidLinkHasItsOwnColor() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "[[budget]] and [[missing]]\n"));
  QVERIFY(data.put(*repository, u"budget.md"_s, "# Budget\n"));
  Viewer viewer(data);
  viewer.rows().setLinkColor(QColor(Qt::blue));
  viewer.rows().setInvalidLinkColor(QColor(Qt::red));

  QVERIFY(viewer.open(u"note.md"_s));

  QCOMPARE(viewer.rows().rowCount(), 1);
  QTextDocument shown;
  shown.setHtml(viewer.at(0, NoteDocumentModel::TextRole).toString());
  QCOMPARE(formatOf(shown, u"budget").foreground().color(), QColor(Qt::blue));
  QCOMPARE(formatOf(shown, u"missing").foreground().color(), QColor(Qt::red));
}

void tst_NoteDocumentModel::rowKnowsItsSourceLine() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s,
                   "| a | b |\n|---|---|\n| 1 | 2 |\n\nafter\n"));
  Viewer viewer(data);

  QVERIFY(viewer.open(u"note.md"_s));

  QCOMPARE(columnOf(viewer.rows(), NoteDocumentModel::LineRole),
           (QStringList{u"0"_s, u"4"_s}));
}

QTEST_MAIN(tst_NoteDocumentModel)
#include "tst_notedocumentmodel.moc"
