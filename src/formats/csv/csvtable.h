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

// A record of a CsvTable, as a place in the text of the file or in the text
// of the edits.
struct CsvTableRecord {
  qsizetype start = 0;
  // With no line end.
  qsizetype length = 0;
  qint32 fieldCount = 1;
  CsvLineEnd lineEnd = CsvLineEnd::None;
  // In the text of the edits.
  bool edited = false;
};

// A change of a CsvTable. Each command of the table gives the change that
// undoes it, and CsvTable::apply() gives the change that undoes the one that
// it makes.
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

  CsvChange() = default;

private:
  friend class CsvTable;

  CsvChange(Kind kind, CsvRange range, qsizetype destination = 0)
      : m_kind(kind), m_range(range), m_destination(destination) {}

  Kind m_kind = Kind::Values;
  CsvRange m_range;
  qsizetype m_destination = 0;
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

  // Each command gives the change that undoes it, and an empty change if it
  // changes nothing.
  std::expected<CsvChange, CsvRefusal> setValue(CsvCell cell,
                                                QStringView value);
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
  // Makes `change`, which this table gave, in the order of the undo, and
  // gives the change that undoes it.
  CsvChange apply(const CsvChange &change);

private:
  struct CachedFields {
    // The text whose fields these are, as in CsvTableRecord.
    qsizetype start = -1;
    qsizetype length = 0;
    bool edited = false;
    QList<CsvField> fields;
  };

  static constexpr std::size_t cachedRecords = 256;

  void readRecords();
  void updateColumnCount();
  [[nodiscard]] QStringView textOf(const CsvTableRecord &record) const;
  [[nodiscard]] QList<CsvField> fieldsOf(qsizetype index) const;
  // Views into the text of the table, until the next command.
  [[nodiscard]] QList<QStringView> cellsOf(qsizetype index) const;
  [[nodiscard]] QString textWithValue(CsvCell cell, QStringView value) const;
  // A field for each value and for each column at least.
  [[nodiscard]] QString pastedText(const QStringList &values) const;
  [[nodiscard]] QString convertedNumber(const QString &value,
                                        CsvDecimal decimal) const;
  [[nodiscard]] std::expected<QString, CsvRefusal>
  convertedRecord(qsizetype index, const CsvFormat &format) const;
  // `record` with `text` as its text, which goes to the end of m_edits.
  CsvTableRecord addText(CsvTableRecord record, const QString &text,
                         qsizetype fieldCount);
  CsvChange insertRecords(qsizetype place, QList<CsvTableRecord> records);
  CsvChange editColumns(CsvChange change);
  // Gives the records of `change`, and the one after them, the line ends that
  // keep each record of text() a record of its own.
  void keepRecordsApart(CsvChange &change) const;
  CsvChange applyCommand(CsvChange change);
  void replaceRecords(const CsvChange &change);

  CsvFormat m_format;
  std::optional<CsvError> m_error;
  bool m_byteOrderMark = false;
  bool m_givesBytesBack = true;
  // The decoded file, with no byte order mark.
  QString m_source;
  // The text of each record that a command wrote. It only grows, so each
  // CsvTableRecord in a CsvChange stays valid.
  QString m_edits;
  QList<CsvTableRecord> m_records;
  qsizetype m_columnCount = 0;
  // value() writes it, so a table is for one thread at a time.
  mutable std::array<CachedFields, cachedRecords> m_fieldCache;
};
