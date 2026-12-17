#include "appconfiguration.h"
#include "appdata.h"
#include "formatregistry.h"
#include "markdownformat.h"
#include "noteformats.h"
#include "pickermodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModel>
#include <QObject>
#include <QStringList>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

// The row count of a view that knows only what the signals of a model tell.
class RowsSeen {
public:
  explicit RowsSeen(QAbstractItemModel &model) : m_count(model.rowCount()) {
    const auto recount = [this, &model] { m_count = model.rowCount(); };
    QObject::connect(&model, &QAbstractItemModel::modelReset, &m_context,
                     recount);
    QObject::connect(&model, &QAbstractItemModel::rowsInserted, &m_context,
                     recount);
    QObject::connect(&model, &QAbstractItemModel::rowsRemoved, &m_context,
                     recount);
  }

  [[nodiscard]] int count() const { return m_count; }

private:
  QObject m_context;
  int m_count;
};

} // namespace

class tst_PickerModel : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void noteFilterOffersNoNewNoteBeforeTheNotesLoad();
  void reloadTellsTheViewThatTheCreateRowGoes();
  void pickedTableKeepsItsExtension();
};

void tst_PickerModel::init() { QTest::failOnWarning(); }

void tst_PickerModel::noteFilterOffersNoNewNoteBeforeTheNotesLoad() {
  PickerModel model;
  model.setKind(PickerModel::Kind::Tags);
  model.setKind(PickerModel::Kind::Notes);

  model.setFilter(u"Plan"_s);

  QVERIFY(!model.createsAt(0));
}

void tst_PickerModel::reloadTellsTheViewThatTheCreateRowGoes() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Plan.md"_s, "# Plan\n"));
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  PickerModel model;
  model.setWorkspace(&workspace);
  model.setFilter(u"Nothing"_s);
  model.reload();
  QTRY_VERIFY(model.createsAt(0));
  const RowsSeen seen(model);

  model.reload();

  QCOMPARE(model.rowCount(), 0);
  QCOMPARE(seen.count(), 0);
}

void tst_PickerModel::pickedTableKeepsItsExtension() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Plans/data.csv"_s, "a,b\n"));
  FormatRegistry formats;
  QVERIFY(formats.add(std::make_unique<MarkdownFormat>()));
  QVERIFY(formats.add(
      std::make_unique<TestFormat>(u"table"_s, QStringList{u"csv"_s})));
  Workspace workspace(data.path(), formats, thursdayMorning);
  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  AppConfiguration configuration(data.configurationPath());
  PickerModel model;
  model.setConfiguration(&configuration);
  model.setWorkspace(&workspace);
  model.reload();
  QTRY_COMPARE(model.rowCount(), 1);
  QStringList links;

  for (const auto style : {AppConfiguration::LinkStyle::WikiName,
                           AppConfiguration::LinkStyle::WikiNameAndTitle,
                           AppConfiguration::LinkStyle::Markdown}) {
    configuration.setLinkStyle(style);
    links.append(model.insertionAt(0));
  }

  QCOMPARE(links, (QStringList{u"[[data.csv]]"_s, u"[[data.csv|data.csv]]"_s,
                               u"[data.csv](Plans/data.csv)"_s}));
}

QTEST_GUILESS_MAIN(tst_PickerModel)
#include "tst_pickermodel.moc"
