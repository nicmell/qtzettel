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
// record gives the titles and is no row.
//
// A command takes the selection of the view and its current cell, and gives
// the selection that follows it. A selection of kind None keeps the one of the
// view. A command that the table refuses changes nothing and emits refused().
class CsvTableModel : public QAbstractTableModel {
  Q_OBJECT

public:
  enum Role {
    // bool: the value is a number in the decimal sign of the format.
    NumberRole = Qt::UserRole + 1,
    // bool: the cell is after the end of a short record.
    MissingRole,
  };

  explicit CsvTableModel(QObject *parent = nullptr);

  // Reads `bytes` in `format`, and ends the history.
  void read(QByteArrayView bytes, const CsvFormat &format);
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

  [[nodiscard]] bool canUndo() const { return !m_undo.isEmpty(); }
  [[nodiscard]] bool canRedo() const { return !m_redo.isEmpty(); }
  CsvSelection undo();
  CsvSelection redo();

Q_SIGNALS:
  void refused(const QString &message);

private:
  [[nodiscard]] int titleRecords() const;
  [[nodiscard]] QList<int> rowsOf(const CsvSelection &selection,
                                  const QModelIndex &current) const;
  [[nodiscard]] QList<int> columnsOf(const CsvSelection &selection,
                                     const QModelIndex &current) const;
  [[nodiscard]] QString copiedRow(int row, const QList<int> &columns) const;
  // Takes a command that the table made, and makes it again with the signals
  // of the model. False if the table refused it.
  bool take(const std::expected<CsvChange, CsvRefusal> &made,
            QList<CsvChange> &entry, CsvSelection &selection);
  // Puts the changes of a command into the history.
  CsvSelection commit(QList<CsvChange> entry, const CsvSelection &selection);
  // Makes `change` with the signals of the model, and gives its inverse.
  CsvChange applyWithSignals(const CsvChange &change, CsvSelection &selection);
  CsvChange applyToRows(const CsvChange &change, CsvSelection &selection);
  CsvChange applyToColumns(const CsvChange &change, CsvSelection &selection);
  void emitValuesChanged(CsvRange records);
  void updateColumnCount();
  CsvSelection insertRow(int row);
  CsvSelection insertColumn(int column);
  CsvSelection moveRowsBy(const QList<int> &rows, int step);
  CsvSelection moveColumnsBy(const QList<int> &columns, int step);
  CsvSelection setValues(const QList<CsvCell> &cells, const QString &value);
  // Makes the changes of a history entry, and gives the entry that reverts
  // them.
  QList<CsvChange> replay(const QList<CsvChange> &entry,
                          CsvSelection &selection);

  CsvTable m_table;
  // The columns that the views know.
  int m_columnCount = 0;
  // Each command or undo gives one entry: the changes that revert it, in the
  // order that they were made.
  QList<QList<CsvChange>> m_undo;
  QList<QList<CsvChange>> m_redo;
};
