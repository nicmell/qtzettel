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
  setTable(CsvTable(bytes, format));
}

void CsvTableModel::setTable(CsvTable table) {
  beginResetModel();
  m_table = std::move(table);
  m_columnCount = static_cast<int>(m_table.columnCount());
  m_undo.clear();
  m_redo.clear();
  endResetModel();
  Q_EMIT historyChanged();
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
  HistoryEntry entry;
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
  HistoryEntry entry;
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
  HistoryEntry entry;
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
  HistoryEntry entry;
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
  QList<qsizetype> records;
  QList<qsizetype> columns;
  const int titles = titleRecords();
  if (selection.kind == CsvSelection::Kind::Rows) {
    const QList<int> rows = rowsOf(selection, current);
    records.reserve(rows.size());
    for (const int row : rows) {
      records.append(row + titles);
    }
    columns.resize(m_columnCount);
    std::ranges::copy(std::views::iota(qsizetype{0}, qsizetype{m_columnCount}),
                      columns.begin());
  } else if (selection.kind == CsvSelection::Kind::Columns) {
    records.resize(rowCount());
    std::ranges::copy(
        std::views::iota(qsizetype{titles}, qsizetype{titles} + rowCount()),
        records.begin());
    const QList<int> selected = columnsOf(selection, current);
    columns.assign(selected.cbegin(), selected.cend());
  } else if (isCell(current)) {
    records = {current.row() + titles};
    columns = {current.column()};
  }
  if (records.isEmpty() || columns.isEmpty()) {
    return {};
  }
  HistoryEntry entry;
  CsvSelection after;
  take(m_table.clear(records, columns), entry, after);
  commit(std::move(entry), after);
  return {};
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
  } else if (isCell(current)) {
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
  const bool currentCell = isCell(current);
  if (rows.size() == 1 && rows.first().size() == 1 &&
      selection.kind == CsvSelection::Kind::None && currentCell) {
    HistoryEntry entry;
    CsvSelection after;
    take(m_table.setValue({.record = current.row() + titleRecords(),
                           .column = current.column()},
                          rows.first().first()),
         entry, after);
    commit(std::move(entry), after);
    return {};
  }
  const QList<int> selected = rowsOf(selection, QModelIndex());
  int place = rowCount();
  if (!selected.isEmpty()) {
    place = selected.last() + 1;
  } else if (currentCell) {
    place = current.row() + 1;
  }
  HistoryEntry entry;
  CsvSelection after;
  take(m_table.paste(place + titleRecords(), rows), entry, after);
  return commit(std::move(entry), after);
}

CsvSelection CsvTableModel::undo() {
  CsvSelection selection;
  if (!m_undo.isEmpty()) {
    m_redo.append(replay(m_undo.takeLast(), selection));
    Q_EMIT historyChanged();
  }
  return selection;
}

CsvSelection CsvTableModel::redo() {
  CsvSelection selection;
  if (!m_redo.isEmpty()) {
    m_undo.append(replay(m_redo.takeLast(), selection));
    Q_EMIT historyChanged();
  }
  return selection;
}

QList<CsvRange> CsvTableModel::runsOf(const QList<int> &items) {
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

bool CsvTableModel::isCell(const QModelIndex &index) const {
  return index.isValid() && checkIndex(index, CheckIndexOption::IndexIsValid);
}

QString CsvTableModel::letters(int column) { return columnLetters(column); }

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
  if (isCell(current)) {
    return {current.row()};
  }
  return {};
}

QList<int> CsvTableModel::columnsOf(const CsvSelection &selection,
                                    const QModelIndex &current) const {
  if (selection.kind == CsvSelection::Kind::Columns) {
    return validItems(selection.items, m_columnCount);
  }
  if (isCell(current)) {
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

bool CsvTableModel::take(const std::expected<CsvChange, CsvRefusal> &change,
                         HistoryEntry &entry, CsvSelection &selection) {
  if (!change) {
    Q_EMIT refused(change.error().message);
    return false;
  }
  if (change->range().count > 0) {
    entry.changes.append(applyWithSignals(*change, selection));
    entry.textSize += change->textSize();
  }
  return true;
}

CsvSelection CsvTableModel::commit(HistoryEntry entry,
                                   const CsvSelection &selection) {
  if (entry.changes.isEmpty()) {
    return {};
  }
  m_undo.append(std::move(entry));
  m_redo.clear();
  qsizetype bytes = 0;
  for (const HistoryEntry &kept : std::as_const(m_undo)) {
    bytes += bytesOf(kept);
  }
  qsizetype dropped = 0;
  while (m_undo.size() - dropped > 1 &&
         (m_undo.size() - dropped > maxHistory || bytes > maxHistoryBytes)) {
    bytes -= bytesOf(m_undo.at(dropped));
    ++dropped;
  }
  m_undo.remove(0, dropped);
  Q_EMIT historyChanged();
  return selection;
}

qsizetype CsvTableModel::bytesOf(const HistoryEntry &entry) {
  qsizetype records = 0;
  for (const CsvChange &change : entry.changes) {
    records += change.recordCount();
  }
  return entry.textSize + (records * qsizetype{sizeof(CsvTableRecord)});
}

CsvChange CsvTableModel::applyWithSignals(const CsvChange &change,
                                          CsvSelection &selection) {
  switch (change.kind()) {
  case CsvChange::Kind::Values: {
    CsvChange inverse = m_table.apply(change);
    emitValuesChanged(change.range(), change.columns());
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

void CsvTableModel::emitValuesChanged(CsvRange records, CsvRange columns) {
  const int titles = titleRecords();
  const auto firstColumn = static_cast<int>(columns.first);
  const auto lastColumn = static_cast<int>(
      qMin(columns.first + columns.count, qsizetype{m_columnCount}) - 1);
  if (firstColumn > lastColumn) {
    return;
  }
  if (titles == 1 && records.first == 0) {
    Q_EMIT headerDataChanged(Qt::Horizontal, firstColumn, lastColumn);
  }
  const auto first =
      static_cast<int>(qMax(records.first, qsizetype{titles})) - titles;
  const auto last =
      static_cast<int>(records.first + records.count) - titles - 1;
  if (first <= last) {
    Q_EMIT dataChanged(index(first, firstColumn), index(last, lastColumn));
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
  HistoryEntry entry;
  CsvSelection after;
  take(m_table.insertRows({.first = row + titleRecords(), .count = 1}), entry,
       after);
  return commit(std::move(entry), after);
}

CsvSelection CsvTableModel::insertColumn(int column) {
  HistoryEntry entry;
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
  HistoryEntry entry;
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
  HistoryEntry entry;
  CsvSelection after;
  for (const CsvRange run : std::as_const(runs)) {
    if (!take(m_table.moveColumns(run, run.first + step), entry, after)) {
      break;
    }
  }
  return commit(std::move(entry), after);
}

CsvTableModel::HistoryEntry CsvTableModel::replay(const HistoryEntry &entry,
                                                  CsvSelection &selection) {
  HistoryEntry inverse{.changes = {}, .textSize = entry.textSize};
  inverse.changes.reserve(entry.changes.size());
  for (const CsvChange &change : std::views::reverse(entry.changes)) {
    inverse.changes.append(applyWithSignals(change, selection));
  }
  return inverse;
}
