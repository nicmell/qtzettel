#pragma once

#include "csvformat.h"
#include "csvreader.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>

// A cell of a CsvTable, from 0. With "Header" on, record 0 holds the titles.
struct CsvCell {
  qsizetype record = 0;
  qsizetype column = 0;

  friend bool operator==(const CsvCell &, const CsvCell &) = default;
};

// Records or columns of a CsvTable, from 0.
struct CsvRange {
  qsizetype first = 0;
  qsizetype count = 0;

  friend bool operator==(const CsvRange &, const CsvRange &) = default;
};

// A value or a command that a CsvTable does not take.
struct CsvRefusal {
  // For the user.
  QString message;
  // The cell whose value does not fit, for CsvTable::converted().
  std::optional<CsvCell> cell;
};

enum class CsvLineEnd : std::uint8_t { None, Lf, Cr, CrLf };

// A record of a CsvTable, as a place in a text that it shares: the text of the
// file, or the text of the command that wrote it.
struct CsvTableRecord {
  QString text;
  qsizetype start = 0;
  // With no line end.
  qsizetype length = 0;
  qint32 fieldCount = 1;
  CsvLineEnd lineEnd = CsvLineEnd::None;
};
Q_DECLARE_TYPEINFO(CsvTableRecord, Q_RELOCATABLE_TYPE);

// A change of a CsvTable. Each command of the table gives the change that it
// makes, for CsvTable::apply(), which gives the change that undoes it. A
// change fits only the table that gave it, in the state that it had then.
class CsvChange {
public:
  enum class Kind {
    Values,
    InsertRows,
    RemoveRows,
    MoveRows,
    InsertColumns,
    RemoveColumns,
    MoveColumns,
  };

  [[nodiscard]] Kind kind() const { return m_kind; }
  // Records for the kinds of values and rows, columns for the others. Empty
  // for a change that changes nothing.
  [[nodiscard]] CsvRange range() const { return m_range; }
  // For a move, the place of the first record or column of range() after it.
  // 0 for the other kinds.
  [[nodiscard]] qsizetype destination() const { return m_destination; }
  // For the kind of values, the columns whose cells change.
  [[nodiscard]] CsvRange columns() const { return m_columns; }
  // The bytes of the text that the command that gave this change wrote. 0 for
  // a change that apply() gave.
  [[nodiscard]] qsizetype textSize() const { return m_textSize; }
  // The records that the change holds.
  [[nodiscard]] qsizetype recordCount() const { return m_records.size(); }

  CsvChange() = default;

private:
  friend class CsvTable;

  CsvChange(Kind kind, CsvRange range, qsizetype destination = 0)
      : m_kind(kind), m_range(range), m_destination(destination) {}

  Kind m_kind = Kind::Values;
  CsvRange m_range;
  qsizetype m_destination = 0;
  CsvRange m_columns;
  qsizetype m_textSize = 0;
  // m_records take the place of m_replaced records from m_at.
  qsizetype m_at = 0;
  qsizetype m_replaced = 0;
  QList<CsvTableRecord> m_records;
};

// A CSV file, read in one format, with the edits of the user. A record that no
// command changed keeps the text of the file, and so does a field that no edit
// changed.
class CsvTable {
public:
  // Reads `bytes` in `format`.
  CsvTable(QByteArrayView bytes, const CsvFormat &format);

  [[nodiscard]] const CsvFormat &format() const { return m_format; }
  // The error that stopped the read. The table holds the records before it.
  [[nodiscard]] std::optional<CsvError> error() const { return m_error; }
  // False after an error, and if the encoding does not give back the bytes of
  // the file.
  [[nodiscard]] bool isWritable() const;
  // Why the table is not writable. Empty if it is.
  [[nodiscard]] QString readOnlyMessage() const;
  [[nodiscard]] qsizetype recordCount() const { return m_records.size(); }
  // The number of fields of the longest record.
  [[nodiscard]] qsizetype columnCount() const { return m_columnCount; }
  [[nodiscard]] qsizetype fieldCount(qsizetype record) const;
  // Empty for a cell after the end of its record.
  [[nodiscard]] QString value(CsvCell cell) const;
  // The text of the file, with no byte order mark.
  [[nodiscard]] QString text() const;
  // The file in the encoding of the table, with its byte order mark.
  [[nodiscard]] std::expected<QByteArray, CsvRefusal> bytes() const;
  // A copy of the table in `format`, as "Convert…" writes it.
  [[nodiscard]] std::expected<QByteArray, CsvRefusal>
  converted(const CsvFormat &format) const;

  // The most records and columns that a command can make.
  static constexpr qsizetype maxRecords = 1'048'576;
  static constexpr qsizetype maxColumns = 16'384;

  // Each command gives the change that it makes, and an empty change if it
  // changes nothing. It changes nothing in the table.
  std::expected<CsvChange, CsvRefusal> setValue(CsvCell cell,
                                                QStringView value);
  // Empties the cells of `columns` in `records`. Both are in order.
  std::expected<CsvChange, CsvRefusal> clear(const QList<qsizetype> &records,
                                             const QList<qsizetype> &columns);
  std::expected<CsvChange, CsvRefusal> insertRows(CsvRange rows);
  // New records from `place`, with the values of `rows` and a field for each
  // column at least.
  std::expected<CsvChange, CsvRefusal> paste(qsizetype place,
                                             const QList<QStringList> &rows);
  std::expected<CsvChange, CsvRefusal> removeRows(CsvRange rows);
  // Moves `rows` so that the first of them is at `destination`.
  std::expected<CsvChange, CsvRefusal> moveRows(CsvRange rows,
                                                qsizetype destination);
  std::expected<CsvChange, CsvRefusal> insertColumns(CsvRange columns);
  std::expected<CsvChange, CsvRefusal> removeColumns(CsvRange columns);
  // Moves `columns` so that the first of them is at `destination`.
  std::expected<CsvChange, CsvRefusal> moveColumns(CsvRange columns,
                                                   qsizetype destination);
  // Makes `change`, which this table gave, and gives the change that undoes
  // it.
  CsvChange apply(const CsvChange &change);

private:
  struct CachedFields {
    // The record and the value of m_changes for these fields.
    qsizetype record = -1;
    quint64 changes = 0;
    QList<CsvField> fields;
  };

  static constexpr std::size_t cachedRecords = 256;

  void readRecords(const QString &source);
  void countFields(const CsvTableRecord &record, qsizetype step);
  [[nodiscard]] static QStringView textOf(const CsvTableRecord &record);
  [[nodiscard]] QList<CsvField> fieldsOf(qsizetype index) const;
  // Views into the text of the table, until the next command.
  [[nodiscard]] QList<QStringView> cellsOf(qsizetype index) const;
  [[nodiscard]] QString textWithValue(CsvCell cell, QStringView value) const;
  // The text of record `index` with the cells of `columns` empty. None if
  // they are empty already.
  [[nodiscard]] std::optional<QString>
  clearedText(qsizetype index, const QList<qsizetype> &columns) const;
  // A field for each value and for each column at least.
  [[nodiscard]] QString pastedText(const QStringList &values) const;
  [[nodiscard]] QString convertedNumber(const QString &value,
                                        CsvDecimal decimal) const;
  [[nodiscard]] std::expected<QString, CsvRefusal>
  convertedRecord(qsizetype index, const CsvFormat &format) const;
  // Rule 6 of the contract, for a record with no line end at `place` of
  // `order`, which takes the place of the records from `first`.
  [[nodiscard]] CsvLineEnd lineEndAt(const QList<CsvTableRecord> &order,
                                     qsizetype first, qsizetype place) const;
  [[nodiscard]] CsvChange insertRecords(qsizetype place,
                                        QList<CsvTableRecord> records,
                                        qsizetype textSize) const;
  [[nodiscard]] CsvChange editColumns(CsvChange change) const;
  // Gives the records of `change`, and the one after them, the line ends that
  // keep each record of text() a record of its own.
  void keepRecordsApart(CsvChange &change) const;
  void replaceRecords(const CsvChange &change);

  CsvFormat m_format;
  std::optional<CsvError> m_error;
  bool m_byteOrderMark = false;
  bool m_givesBytesBack = true;
  QList<CsvTableRecord> m_records;
  // The number of records for each number of fields.
  std::map<qint32, qsizetype> m_fieldCounts;
  qsizetype m_columnCount = 0;
  // The number of changes that apply() made.
  quint64 m_changes = 0;
  // value() writes it, so a table is for one thread at a time.
  mutable std::array<CachedFields, cachedRecords> m_fieldCache;
};
