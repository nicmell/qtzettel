#pragma once

#include "csvformat.h"
#include "csvtable.h"

#include <QAbstractTableModel>
#include <QByteArray>
#include <QByteArrayView>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QString>
#include <QVariant>

#include <expected>

// Whole rows or whole columns of a CsvTableModel, from 0, in order.
struct CsvSelection {
  enum class Kind { None, Rows, Columns };
  Kind kind = Kind::None;
  QList<int> items;

  friend bool operator==(const CsvSelection &, const CsvSelection &) = default;
};

// A CsvTable for a view, with undo and redo. With "Header" on, the first
// record gives the titles and is no row. The history keeps the last
// maxHistory commands. It drops the oldest ones while the text that they wrote
// and the records that their changes hold pass maxHistoryBytes, but never the
// last one.
//
// A command takes the selection of the view and its current cell, and gives
// the selection that follows it. A selection of kind None keeps the one of the
// view. A command that the table refuses changes nothing and emits refused().
class CsvTableModel : public QAbstractTableModel {
  Q_OBJECT
  Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged FINAL)
  Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged FINAL)

public:
  enum Role {
    // bool: the value is a number in the decimal sign of the format.
    NumberRole = Qt::UserRole + 1,
    // bool: the cell is after the end of a short record.
    MissingRole,
  };

  explicit CsvTableModel(QObject *parent = nullptr);

  static constexpr qsizetype maxHistory = 100;
  static constexpr qsizetype maxHistoryBytes = qsizetype{64} * 1024 * 1024;

  // Reads `bytes` in `format`, and ends the history.
  void read(QByteArrayView bytes, const CsvFormat &format);
  // Shows `table`, and ends the history.
  void setTable(CsvTable table);
  [[nodiscard]] const CsvTable &table() const { return m_table; }

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] int columnCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role = Qt::DisplayRole) const override;
  // A title, or the letters of the column.
  [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation,
                                    int role = Qt::DisplayRole) const override;
  [[nodiscard]] Qt::ItemFlags flags(const QModelIndex &index) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
  bool setData(const QModelIndex &index, const QVariant &value,
               int role = Qt::EditRole) override;
  // Renames a column, with "Header" on.
  bool setHeaderData(int section, Qt::Orientation orientation,
                     const QVariant &value, int role = Qt::EditRole) override;

  CsvSelection addRowAbove(const CsvSelection &selection,
                           const QModelIndex &current);
  CsvSelection addRowBelow(const CsvSelection &selection,
                           const QModelIndex &current);
  CsvSelection deleteRows(const CsvSelection &selection,
                          const QModelIndex &current);
  CsvSelection moveRowsUp(const CsvSelection &selection,
                          const QModelIndex &current);
  CsvSelection moveRowsDown(const CsvSelection &selection,
                            const QModelIndex &current);
  CsvSelection addColumnLeft(const CsvSelection &selection,
                             const QModelIndex &current);
  CsvSelection addColumnRight(const CsvSelection &selection,
                              const QModelIndex &current);
  CsvSelection deleteColumns(const CsvSelection &selection,
                             const QModelIndex &current);
  CsvSelection moveColumnsLeft(const CsvSelection &selection,
                               const QModelIndex &current);
  CsvSelection moveColumnsRight(const CsvSelection &selection,
                                const QModelIndex &current);
  // Empties the cells.
  CsvSelection clear(const CsvSelection &selection, const QModelIndex &current);
  // The text of the cells for the clipboard.
  [[nodiscard]] QString copy(const CsvSelection &selection,
                             const QModelIndex &current) const;
  CsvSelection paste(const QString &text, const CsvSelection &selection,
                     const QModelIndex &current);

  // The letters of `column`, from A.
  [[nodiscard]] static QString letters(int column);
  // The runs of `items`, which are sorted, from the first one.
  [[nodiscard]] static QList<CsvRange> runsOf(const QList<int> &items);

  [[nodiscard]] bool canUndo() const { return !m_undo.isEmpty(); }
  [[nodiscard]] bool canRedo() const { return !m_redo.isEmpty(); }
  CsvSelection undo();
  CsvSelection redo();

Q_SIGNALS:
  void refused(const QString &message);
  void historyChanged();

private:
  // The changes that revert one command, an undo or a redo, in the order that
  // they were made.
  struct HistoryEntry {
    QList<CsvChange> changes;
    // The bytes of the text that the command wrote.
    qsizetype textSize = 0;
  };

  // The text of `entry`, and the records of its changes.
  [[nodiscard]] static qsizetype bytesOf(const HistoryEntry &entry);

  [[nodiscard]] int titleRecords() const;
  // `index` is a cell of this model. checkIndex() warns about an invalid one.
  [[nodiscard]] bool isCell(const QModelIndex &index) const;
  [[nodiscard]] QList<int> rowsOf(const CsvSelection &selection,
                                  const QModelIndex &current) const;
  [[nodiscard]] QList<int> columnsOf(const CsvSelection &selection,
                                     const QModelIndex &current) const;
  [[nodiscard]] QString copiedRow(int row, const QList<int> &columns) const;
  // Makes a change that the table gave for a command, with the signals of the
  // model. False if the table refused the command.
  bool take(const std::expected<CsvChange, CsvRefusal> &change,
            HistoryEntry &entry, CsvSelection &selection);
  // Puts the changes of a command into the history.
  CsvSelection commit(HistoryEntry entry, const CsvSelection &selection);
  // Makes `change` with the signals of the model, and gives its inverse.
  CsvChange applyWithSignals(const CsvChange &change, CsvSelection &selection);
  CsvChange applyToRows(const CsvChange &change, CsvSelection &selection);
  CsvChange applyToColumns(const CsvChange &change, CsvSelection &selection);
  void emitValuesChanged(CsvRange records, CsvRange columns);
  void updateColumnCount();
  CsvSelection insertRow(int row);
  CsvSelection insertColumn(int column);
  CsvSelection moveRowsBy(const QList<int> &rows, int step);
  CsvSelection moveColumnsBy(const QList<int> &columns, int step);
  // Makes the changes of a history entry, and gives the entry that reverts
  // them.
  HistoryEntry replay(const HistoryEntry &entry, CsvSelection &selection);

  CsvTable m_table;
  // The columns that the views know.
  int m_columnCount = 0;
  QList<HistoryEntry> m_undo;
  QList<HistoryEntry> m_redo;
};
