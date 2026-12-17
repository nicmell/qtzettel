#include "appdata.h"
#include "noteformats.h"
#include "pickermodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModel>
#include <QObject>
#include <QTest>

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

QTEST_GUILESS_MAIN(tst_PickerModel)
#include "tst_pickermodel.moc"
