#include "appdata.h"
#include "documentlinkmodels.h"
#include "noteformats.h"
#include "notesession.h"
#include "opennote.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModelTester>
#include <QString>
#include <QStringList>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

// A workspace on a data folder, and the parts of the right panel for its open
// note.
class Panel {
public:
  explicit Panel(const AppData &data)
      : m_workspace(data.path(), noteFormats(), thursdayMorning) {
    m_session.setWorkspace(&m_workspace);
    m_note.setSession(&m_session);
    m_backlinks.setWorkspace(&m_workspace);
  }

  Workspace &workspace() { return m_workspace; }
  OpenNote &note() { return m_note; }
  BacklinkModel &backlinks() { return m_backlinks; }

  // Opens the note at `path` of the start repository, and waits for it.
  [[nodiscard]] bool open(const QString &path) {
    if (!QTest::qWaitFor(
            [this] { return !m_workspace.repositoryId().isEmpty(); })) {
      return false;
    }
    m_workspace.setDocumentPath(path);
    return QTest::qWaitFor([this, &path] { return m_session.path() == path; });
  }

private:
  Workspace m_workspace;
  NoteSession m_session;
  OpenNote m_note;
  BacklinkModel m_backlinks;
  QAbstractItemModelTester m_tester{&m_backlinks};
};

} // namespace

class tst_RightPanel : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void tagsTabShowsTheTagsOfTheOpenNote();
  void backlinksFollowARename();
};

void tst_RightPanel::init() { QTest::failOnWarning(); }

void tst_RightPanel::tagsTabShowsTheTagsOfTheOpenNote() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\n#alpha #shared\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\n#beta #shared\n"));
  Panel panel(data);

  QVERIFY(panel.open(u"a.md"_s));

  QCOMPARE(panel.note().tags(), (QStringList{u"alpha"_s, u"shared"_s}));
}

void tst_RightPanel::backlinksFollowARename() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "[[a]]\n"));
  QVERIFY(data.put(*repository, u"c.md"_s, "[[a2]]\n"));
  Panel panel(data);
  QVERIFY(panel.open(u"a.md"_s));
  QTRY_COMPARE(columnOf(panel.backlinks(), DocumentLinkModel::PathRole),
               QStringList{u"b.md"_s});

  panel.workspace().rename({.path = u"a.md"_s, .newName = u"a2"_s});

  QTRY_COMPARE(panel.workspace().documentPath(), u"a2.md"_s);
  QTRY_COMPARE(columnOf(panel.backlinks(), DocumentLinkModel::PathRole),
               QStringList{u"c.md"_s});
}

QTEST_GUILESS_MAIN(tst_RightPanel)
#include "tst_rightpanel.moc"
