#include "csvtablemodel.h"

#include <QChar>

#include <algorithm>
#include <limits>
#include <ranges>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr int letterCount = 26;

QString columnLetters(int column) {
  QString letters;
  for (int number = column + 1; number > 0;
       number = (number - 1) / letterCount) {
    letters.prepend(QChar(u'A' + ((number - 1) % letterCount)));
  }
  return letters;
}

// Sorted, with no item twice, and each one under `count`.
QList<int> validItems(QList<int> items, int count) {
  std::ranges::sort(items);
  const auto [first, last] = std::ranges::unique(items);
  items.erase(first, last);
  items.removeIf([count](int item) { return item < 0 || item >= count; });
  return items;
}

// The runs of `items`, which are sorted, from the first one.
QList<CsvRange> runsOf(const QList<int> &items) {
  QList<CsvRange> runs;
  for (const int item : items) {
    if (!runs.isEmpty() && runs.last().first + runs.last().count == item) {
      ++runs.last().count;
    } else {
      runs.append({.first = item, .count = 1});
    }
  }
  return runs;
}

// Adds the items of `range` to `selection`, or makes them the selection if it
// has another kind.
void select(CsvSelection &selection, CsvSelection::Kind kind, CsvRange range) {
  if (selection.kind != kind) {
    selection = {.kind = kind, .items = {}};
  }
  for (qsizetype item = range.first; item < range.first + range.count; ++item) {
    selection.items.append(static_cast<int>(item));
  }
  selection.items =
      validItems(selection.items, std::numeric_limits<int>::max());
}

// The item that follows a delete at `place`: that place, or the last item.
CsvSelection afterDelete(CsvSelection::Kind kind, qsizetype place, int count) {
  if (count == 0) {
    return {};
  }
  return {.kind = kind,
          .items = {static_cast<int>(qMin(place, qsizetype{count - 1}))}};
}

QString copiedValue(QString value) {
  value.replace(u"\r\n"_s, u" "_s);
  value.replace(u'\r', u' ');
  value.replace(u'\n', u' ');
  value.replace(u'\t', u' ');
  return value;
}

QList<QStringList> pastedRows(QString text) {
  text.replace(u"\r\n"_s, u"\n"_s);
  text.replace(u'\r', u'\n');
  if (text.endsWith(u'\n')) {
    text.chop(1);
  }
  const QStringList lines = text.split(u'\n');
  QList<QStringList> rows;
  rows.reserve(lines.size());
  for (const QString &line : lines) {
    rows.append(line.split(u'\t'));
  }
  return rows;
}

// The place of the destination of a move, before the move, for
// QAbstractItemModel::beginMoveRows().
int movedBefore(CsvRange range, qsizetype destination) {
  return static_cast<int>(destination > range.first ? destination + range.count
                                                    : destination);
}

} // namespace

CsvTableModel::CsvTableModel(QObject *parent)
    : QAbstractTableModel(parent), m_table(QByteArrayView(), CsvFormat()),
      m_columnCount(static_cast<int>(m_table.columnCount())) {}

void CsvTableModel::read(QByteArrayView bytes, const CsvFormat &format) {
  beginResetModel();
  m_table = CsvTable(bytes, format);
  m_columnCount = static_cast<int>(m_table.columnCount());
  m_undo.clear();
  m_redo.clear();
  endResetModel();
}

int CsvTableModel::rowCount(const QModelIndex &parent) const {
  if (parent.isValid()) {
    return 0;
  }
  return static_cast<int>(
      qMax(qsizetype{0}, m_table.recordCount() - titleRecords()));
}

int CsvTableModel::columnCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : m_columnCount;
}

QVariant CsvTableModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
    return {};
  }
  const CsvCell cell{.record = index.row() + titleRecords(),
                     .column = index.column()};
  switch (role) {
  case Qt::DisplayRole:
  case Qt::EditRole:
    return m_table.value(cell);
  case NumberRole:
    return isCsvNumber(m_table.value(cell), m_table.format().decimal);
  case MissingRole:
    return cell.column >= m_table.fieldCount(cell.record);
  default:
    return {};
  }
}

QVariant CsvTableModel::headerData(int section, Qt::Orientation orientation,
                                   int role) const {
  if (orientation == Qt::Vertical || section < 0 || section >= m_columnCount) {
    return QAbstractTableModel::headerData(section, orientation, role);
  }
  QString title = titleRecords() == 1
                      ? m_table.value({.record = 0, .column = section})
                      : QString();
  if (role == Qt::EditRole) {
    return title;
  }
  if (role == Qt::DisplayRole) {
    return title.isEmpty() ? columnLetters(section) : title;
  }
  return {};
}

Qt::ItemFlags CsvTableModel::flags(const QModelIndex &index) const {
  const Qt::ItemFlags flags = QAbstractTableModel::flags(index);
  return m_table.isWritable() && index.isValid() ? flags | Qt::ItemIsEditable
                                                 : flags;
}

QHash<int, QByteArray> CsvTableModel::roleNames() const {
  QHash<int, QByteArray> names = QAbstractTableModel::roleNames();
  names.insert(NumberRole, "number");
  names.insert(MissingRole, "missing");
  return names;
}

bool CsvTableModel::setData(const QModelIndex &index, const QVariant &value,
                            int role) {
  if (role != Qt::EditRole ||
      !checkIndex(index, CheckIndexOption::IndexIsValid)) {
    return false;
  }
  QList<CsvChange> entry;
  CsvSelection selection;
  const bool made =
      take(m_table.setValue({.record = index.row() + titleRecords(),
                             .column = index.column()},
                            value.toString()),
           entry, selection);
  commit(std::move(entry), selection);
  return made;
}

bool CsvTableModel::setHeaderData(int section, Qt::Orientation orientation,
                                  const QVariant &value, int role) {
  if (role != Qt::EditRole || orientation != Qt::Horizontal ||
      titleRecords() == 0 || section < 0 || section >= m_columnCount) {
    return false;
  }
  QList<CsvChange> entry;
  CsvSelection selection;
  const bool made =
      take(m_table.setValue({.record = 0, .column = section}, value.toString()),
           entry, selection);
  commit(std::move(entry), selection);
  return made;
}

CsvSelection CsvTableModel::addRowAbove(const CsvSelection &selection,
                                        const QModelIndex &current) {
  const QList<int> rows = rowsOf(selection, current);
  return insertRow(rows.isEmpty() ? 0 : rows.first());
}

CsvSelection CsvTableModel::addRowBelow(const CsvSelection &selection,
                                        const QModelIndex &current) {
  const QList<int> rows = rowsOf(selection, current);
  return insertRow(rows.isEmpty() ? rowCount() : rows.last() + 1);
}

CsvSelection CsvTableModel::deleteRows(const CsvSelection &selection,
                                       const QModelIndex &current) {
  QList<CsvChange> entry;
  CsvSelection after;
  QList<CsvRange> runs = runsOf(rowsOf(selection, current));
  std::ranges::reverse(runs);
  for (const CsvRange run : std::as_const(runs)) {
    if (!take(m_table.removeRows(
                  {.first = run.first + titleRecords(), .count = run.count}),
              entry, after)) {
      break;
    }
  }
  return commit(std::move(entry), after);
}

CsvSelection CsvTableModel::moveRowsUp(const CsvSelection &selection,
                                       const QModelIndex &current) {
  return moveRowsBy(rowsOf(selection, current), -1);
}

CsvSelection CsvTableModel::moveRowsDown(const CsvSelection &selection,
                                         const QModelIndex &current) {
  return moveRowsBy(rowsOf(selection, current), 1);
}

CsvSelection CsvTableModel::addColumnLeft(const CsvSelection &selection,
                                          const QModelIndex &current) {
  const QList<int> columns = columnsOf(selection, current);
  return insertColumn(columns.isEmpty() ? 0 : columns.first());
}

CsvSelection CsvTableModel::addColumnRight(const CsvSelection &selection,
                                           const QModelIndex &current) {
  const QList<int> columns = columnsOf(selection, current);
  return insertColumn(columns.isEmpty() ? m_columnCount : columns.last() + 1);
}

CsvSelection CsvTableModel::deleteColumns(const CsvSelection &selection,
                                          const QModelIndex &current) {
  QList<CsvChange> entry;
  CsvSelection after;
  QList<CsvRange> runs = runsOf(columnsOf(selection, current));
  std::ranges::reverse(runs);
  for (const CsvRange run : std::as_const(runs)) {
    if (!take(m_table.removeColumns(run), entry, after)) {
      break;
    }
  }
  return commit(std::move(entry), after);
}

CsvSelection CsvTableModel::moveColumnsLeft(const CsvSelection &selection,
                                            const QModelIndex &current) {
  return moveColumnsBy(columnsOf(selection, current), -1);
}

CsvSelection CsvTableModel::moveColumnsRight(const CsvSelection &selection,
                                             const QModelIndex &current) {
  return moveColumnsBy(columnsOf(selection, current), 1);
}

CsvSelection CsvTableModel::clear(const CsvSelection &selection,
                                  const QModelIndex &current) {
  QList<CsvCell> cells;
  const int titles = titleRecords();
  if (selection.kind == CsvSelection::Kind::Rows) {
    const QList<int> rows = rowsOf(selection, current);
    cells.reserve(rows.size() * m_columnCount);
    for (const int row : rows) {
      for (int column = 0; column < m_table.fieldCount(row + titles);
           ++column) {
        cells.append({.record = row + titles, .column = column});
      }
    }
  } else if (selection.kind == CsvSelection::Kind::Columns) {
    const QList<int> columns = columnsOf(selection, current);
    cells.reserve(qsizetype{rowCount()} * columns.size());
    for (int row = 0; row < rowCount(); ++row) {
      for (const int column : columns) {
        cells.append({.record = row + titles, .column = column});
      }
    }
  } else if (checkIndex(current, CheckIndexOption::IndexIsValid)) {
    cells.append(
        {.record = current.row() + titles, .column = current.column()});
  }
  return setValues(cells, QString());
}

QString CsvTableModel::copy(const CsvSelection &selection,
                            const QModelIndex &current) const {
  QStringList lines;
  if (selection.kind == CsvSelection::Kind::Rows) {
    QList<int> all(m_columnCount);
    std::ranges::copy(std::views::iota(0, m_columnCount), all.begin());
    const QList<int> rows = rowsOf(selection, current);
    lines.reserve(rows.size());
    for (const int row : rows) {
      lines.append(copiedRow(row, all));
    }
  } else if (selection.kind == CsvSelection::Kind::Columns) {
    const QList<int> columns = columnsOf(selection, current);
    lines.reserve(rowCount());
    for (int row = 0; row < rowCount(); ++row) {
      lines.append(copiedRow(row, columns));
    }
  } else if (checkIndex(current, CheckIndexOption::IndexIsValid)) {
    lines.append(copiedRow(current.row(), {current.column()}));
  }
  return lines.join(u'\n');
}

CsvSelection CsvTableModel::paste(const QString &text,
                                  const CsvSelection &selection,
                                  const QModelIndex &current) {
  if (text.isEmpty()) {
    return {};
  }
  const QList<QStringList> rows = pastedRows(text);
  const bool currentCell = checkIndex(current, CheckIndexOption::IndexIsValid);
  if (rows.size() == 1 && rows.first().size() == 1 &&
      selection.kind == CsvSelection::Kind::None && currentCell) {
    return setValues({{.record = current.row() + titleRecords(),
                       .column = current.column()}},
                     rows.first().first());
  }
  const QList<int> selected = rowsOf(selection, QModelIndex());
  int place = rowCount();
  if (!selected.isEmpty()) {
    place = selected.last() + 1;
  } else if (currentCell) {
    place = current.row() + 1;
  }
  QList<CsvChange> entry;
  CsvSelection after;
  take(m_table.paste(place + titleRecords(), rows), entry, after);
  return commit(std::move(entry), after);
}

CsvSelection CsvTableModel::undo() {
  CsvSelection selection;
  if (!m_undo.isEmpty()) {
    m_redo.append(replay(m_undo.takeLast(), selection));
  }
  return selection;
}

CsvSelection CsvTableModel::redo() {
  CsvSelection selection;
  if (!m_redo.isEmpty()) {
    m_undo.append(replay(m_redo.takeLast(), selection));
  }
  return selection;
}

int CsvTableModel::titleRecords() const {
  return m_table.format().header == CsvHeader::On && m_table.recordCount() > 0
             ? 1
             : 0;
}

QList<int> CsvTableModel::rowsOf(const CsvSelection &selection,
                                 const QModelIndex &current) const {
  if (selection.kind == CsvSelection::Kind::Rows) {
    return validItems(selection.items, rowCount());
  }
  if (checkIndex(current, CheckIndexOption::IndexIsValid)) {
    return {current.row()};
  }
  return {};
}

QList<int> CsvTableModel::columnsOf(const CsvSelection &selection,
                                    const QModelIndex &current) const {
  if (selection.kind == CsvSelection::Kind::Columns) {
    return validItems(selection.items, m_columnCount);
  }
  if (checkIndex(current, CheckIndexOption::IndexIsValid)) {
    return {current.column()};
  }
  return {};
}

QString CsvTableModel::copiedRow(int row, const QList<int> &columns) const {
  QStringList values;
  values.reserve(columns.size());
  for (const int column : columns) {
    values.append(copiedValue(
        m_table.value({.record = row + titleRecords(), .column = column})));
  }
  return values.join(u'\t');
}

bool CsvTableModel::take(const std::expected<CsvChange, CsvRefusal> &made,
                         QList<CsvChange> &entry, CsvSelection &selection) {
  if (!made) {
    Q_EMIT refused(made.error().message);
    return false;
  }
  if (made->range().count > 0) {
    // The table made the command with no signal: undo it, and make it again.
    const CsvChange again = m_table.apply(*made);
    entry.append(applyWithSignals(again, selection));
  }
  return true;
}

CsvSelection CsvTableModel::commit(QList<CsvChange> entry,
                                   const CsvSelection &selection) {
  if (entry.isEmpty()) {
    return {};
  }
  m_undo.append(std::move(entry));
  m_redo.clear();
  return selection;
}

CsvChange CsvTableModel::applyWithSignals(const CsvChange &change,
                                          CsvSelection &selection) {
  switch (change.kind()) {
  case CsvChange::Kind::Values: {
    CsvChange inverse = m_table.apply(change);
    emitValuesChanged(change.range());
    updateColumnCount();
    return inverse;
  }
  case CsvChange::Kind::InsertRows:
  case CsvChange::Kind::RemoveRows:
  case CsvChange::Kind::MoveRows:
    return applyToRows(change, selection);
  default:
    return applyToColumns(change, selection);
  }
}

CsvChange CsvTableModel::applyToRows(const CsvChange &change,
                                     CsvSelection &selection) {
  const CsvRange records = change.range();
  const auto first = static_cast<int>(records.first) - titleRecords();
  const auto last = first + static_cast<int>(records.count) - 1;
  CsvChange inverse;
  if (change.kind() == CsvChange::Kind::InsertRows) {
    beginInsertRows({}, first, last);
    inverse = m_table.apply(change);
    endInsertRows();
    select(selection, CsvSelection::Kind::Rows,
           {.first = first, .count = records.count});
  } else if (change.kind() == CsvChange::Kind::RemoveRows) {
    beginRemoveRows({}, first, last);
    inverse = m_table.apply(change);
    endRemoveRows();
    selection = afterDelete(CsvSelection::Kind::Rows, first, rowCount());
  } else {
    const auto destination =
        static_cast<int>(change.destination()) - titleRecords();
    beginMoveRows(
        {}, first, last, {},
        movedBefore({.first = first, .count = records.count}, destination));
    inverse = m_table.apply(change);
    endMoveRows();
    select(selection, CsvSelection::Kind::Rows,
           {.first = destination, .count = records.count});
  }
  updateColumnCount();
  return inverse;
}

CsvChange CsvTableModel::applyToColumns(const CsvChange &change,
                                        CsvSelection &selection) {
  const CsvRange columns = change.range();
  const auto first = static_cast<int>(columns.first);
  const auto last = first + static_cast<int>(columns.count) - 1;
  CsvChange inverse;
  if (change.kind() == CsvChange::Kind::InsertColumns) {
    beginInsertColumns({}, first, last);
    inverse = m_table.apply(change);
    m_columnCount = static_cast<int>(m_table.columnCount());
    endInsertColumns();
    select(selection, CsvSelection::Kind::Columns, columns);
  } else if (change.kind() == CsvChange::Kind::RemoveColumns) {
    beginRemoveColumns({}, first, last);
    inverse = m_table.apply(change);
    m_columnCount = static_cast<int>(m_table.columnCount());
    endRemoveColumns();
    selection = afterDelete(CsvSelection::Kind::Columns, first, m_columnCount);
  } else {
    beginMoveColumns({}, first, last, {},
                     movedBefore(columns, change.destination()));
    inverse = m_table.apply(change);
    endMoveColumns();
    select(selection, CsvSelection::Kind::Columns,
           {.first = change.destination(), .count = columns.count});
  }
  if (titleRecords() == 1) {
    Q_EMIT headerDataChanged(Qt::Horizontal, 0, m_columnCount - 1);
  }
  // A remove or a move changes the number of fields of short records, which
  // the signals of the columns do not tell.
  if (change.kind() != CsvChange::Kind::InsertColumns && rowCount() > 0 &&
      m_columnCount > 0) {
    Q_EMIT dataChanged(index(0, 0), index(rowCount() - 1, m_columnCount - 1),
                       {MissingRole});
  }
  updateColumnCount();
  return inverse;
}

void CsvTableModel::emitValuesChanged(CsvRange records) {
  const int titles = titleRecords();
  if (titles == 1 && records.first == 0) {
    Q_EMIT headerDataChanged(Qt::Horizontal, 0, m_columnCount - 1);
  }
  const auto first =
      static_cast<int>(qMax(records.first, qsizetype{titles})) - titles;
  const auto last =
      static_cast<int>(records.first + records.count) - titles - 1;
  if (first <= last && m_columnCount > 0) {
    Q_EMIT dataChanged(index(first, 0), index(last, m_columnCount - 1));
  }
}

void CsvTableModel::updateColumnCount() {
  const auto count = static_cast<int>(m_table.columnCount());
  if (count > m_columnCount) {
    beginInsertColumns({}, m_columnCount, count - 1);
    m_columnCount = count;
    endInsertColumns();
  } else if (count < m_columnCount) {
    beginRemoveColumns({}, count, m_columnCount - 1);
    m_columnCount = count;
    endRemoveColumns();
  }
}

CsvSelection CsvTableModel::insertRow(int row) {
  QList<CsvChange> entry;
  CsvSelection after;
  take(m_table.insertRows({.first = row + titleRecords(), .count = 1}), entry,
       after);
  return commit(std::move(entry), after);
}

CsvSelection CsvTableModel::insertColumn(int column) {
  QList<CsvChange> entry;
  CsvSelection after;
  take(m_table.insertColumns({.first = column, .count = 1}), entry, after);
  return commit(std::move(entry), after);
}

CsvSelection CsvTableModel::moveRowsBy(const QList<int> &rows, int step) {
  if (rows.isEmpty() || rows.first() + step < 0 ||
      rows.last() + step >= rowCount()) {
    return {};
  }
  QList<CsvRange> runs = runsOf(rows);
  if (step > 0) {
    std::ranges::reverse(runs);
  }
  QList<CsvChange> entry;
  CsvSelection after;
  for (const CsvRange run : std::as_const(runs)) {
    const qsizetype first = run.first + titleRecords();
    if (!take(m_table.moveRows({.first = first, .count = run.count},
                               first + step),
              entry, after)) {
      break;
    }
  }
  return commit(std::move(entry), after);
}

CsvSelection CsvTableModel::moveColumnsBy(const QList<int> &columns, int step) {
  if (columns.isEmpty() || columns.first() + step < 0 ||
      columns.last() + step >= m_columnCount) {
    return {};
  }
  QList<CsvRange> runs = runsOf(columns);
  if (step > 0) {
    std::ranges::reverse(runs);
  }
  QList<CsvChange> entry;
  CsvSelection after;
  for (const CsvRange run : std::as_const(runs)) {
    if (!take(m_table.moveColumns(run, run.first + step), entry, after)) {
      break;
    }
  }
  return commit(std::move(entry), after);
}

CsvSelection CsvTableModel::setValues(const QList<CsvCell> &cells,
                                      const QString &value) {
  QList<CsvChange> entry;
  CsvSelection after;
  for (const CsvCell &cell : cells) {
    if (!take(m_table.setValue(cell, value), entry, after)) {
      break;
    }
  }
  commit(std::move(entry), after);
  return {};
}

QList<CsvChange> CsvTableModel::replay(const QList<CsvChange> &entry,
                                       CsvSelection &selection) {
  QList<CsvChange> inverses;
  inverses.reserve(entry.size());
  for (const CsvChange &change : std::views::reverse(entry)) {
    inverses.append(applyWithSignals(change, selection));
  }
  return inverses;
}
