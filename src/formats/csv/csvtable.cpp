#include "csvtable.h"

#include "csvencoding.h"

#include <QChar>
#include <QCoreApplication>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr int hexadecimal = 16;
constexpr qsizetype codePointDigits = 4;

// A character that a format cannot write in a field.
struct Misfit {
  enum class Kind {
    // The separator or a line end, with the style `none`.
    NoQuotes,
    Encoding,
  };
  Kind kind = Kind::NoQuotes;
  char32_t character = 0;
};

std::unexpected<CsvRefusal> refused(QString message) {
  return std::unexpected(
      CsvRefusal{.message = std::move(message), .cell = std::nullopt});
}

QString outsideMessage() {
  return QCoreApplication::translate("CsvTable",
                                     "The command is outside the table");
}

bool isRangeOf(CsvRange range, qsizetype size) {
  return range.first >= 0 && range.count >= 1 &&
         range.count <= size - range.first;
}

bool isMove(CsvChange::Kind kind) {
  return kind == CsvChange::Kind::MoveRows ||
         kind == CsvChange::Kind::MoveColumns;
}

CsvChange::Kind inverseKind(CsvChange::Kind kind) {
  switch (kind) {
  case CsvChange::Kind::InsertRows:
    return CsvChange::Kind::RemoveRows;
  case CsvChange::Kind::RemoveRows:
    return CsvChange::Kind::InsertRows;
  case CsvChange::Kind::InsertColumns:
    return CsvChange::Kind::RemoveColumns;
  case CsvChange::Kind::RemoveColumns:
    return CsvChange::Kind::InsertColumns;
  default:
    return kind;
  }
}

CsvLineEnd lineEndOf(QStringView text, const CsvRecord &record) {
  if (record.lineEndLength == 0) {
    return CsvLineEnd::None;
  }
  if (record.lineEndLength == 2) {
    return CsvLineEnd::CrLf;
  }
  return text[record.start + record.length] == u'\r' ? CsvLineEnd::Cr
                                                     : CsvLineEnd::Lf;
}

QStringView lineEndText(CsvLineEnd lineEnd) {
  switch (lineEnd) {
  case CsvLineEnd::None:
    return {};
  case CsvLineEnd::Lf:
    return u"\n";
  case CsvLineEnd::Cr:
    return u"\r";
  case CsvLineEnd::CrLf:
    return u"\r\n";
  }
  return {};
}

// The text of one command, which the records that it writes share.
class CommandText {
public:
  // Appends a copy of `record` with `text` to `records`. finish() gives it the
  // text.
  void add(QList<CsvTableRecord> &records, CsvTableRecord record,
           QStringView text, qsizetype fieldCount) {
    record.start = m_text.size();
    record.length = text.size();
    record.fieldCount = static_cast<qint32>(fieldCount);
    m_text.append(text);
    m_added.append(records.size());
    records.append(std::move(record));
  }

  // Gives the records of add() the text, and gives its size in bytes.
  qsizetype finish(QList<CsvTableRecord> &records) {
    m_text.squeeze();
    for (const qsizetype index : std::as_const(m_added)) {
      records[index].text = m_text;
    }
    return m_text.size() * qsizetype{sizeof(char16_t)};
  }

private:
  QString m_text;
  QList<qsizetype> m_added;
};

// Rule 6 of the contract, for an empty record after a record that ends with
// `previous`.
CsvLineEnd lineEndApart(const CsvTableRecord &record, CsvLineEnd previous) {
  if (record.length > 0 || previous == CsvLineEnd::None) {
    return record.lineEnd;
  }
  if (record.lineEnd == CsvLineEnd::None) {
    return previous;
  }
  if (record.lineEnd == CsvLineEnd::Lf && previous == CsvLineEnd::Cr) {
    return CsvLineEnd::CrLf;
  }
  return record.lineEnd;
}

QList<CsvField> fieldsIn(QStringView text, const CsvFormat &format) {
  CsvReader reader(text, format.separator, format.quotes);
  std::optional<CsvRecord> record = reader.next();
  if (!record) {
    return {CsvField{}};
  }
  return std::move(record->fields);
}

bool hasQuotes(QStringView field, CsvQuotes quotes) {
  return quotes != CsvQuotes::None && field.startsWith(u'"');
}

bool needsQuotes(QStringView value, const CsvFormat &format) {
  if (value.startsWith(u' ') || value.endsWith(u' ')) {
    return true;
  }
  const QChar separator(separatorCharacter(format.separator));
  return std::ranges::any_of(value, [separator](QChar character) {
    return character == separator || character == u'"' || character == u'\r' ||
           character == u'\n';
  });
}

// `value` in quotes, with an escape before each quote, and before each
// backslash in the style `\"`.
QString quotedField(QStringView value, CsvQuotes quotes) {
  const bool backslash = quotes == CsvQuotes::Backslash;
  const QChar escape = backslash ? u'\\' : u'"';
  QString field;
  field.reserve(value.size() + 2);
  field.append(u'"');
  for (const QChar character : value) {
    if (character == u'"' || (backslash && character == u'\\')) {
      field.append(escape);
    }
    field.append(character);
  }
  field.append(u'"');
  return field;
}

// Rule 3 of the contract.
QString fieldText(QStringView value, const CsvFormat &format) {
  if (format.quotes == CsvQuotes::None || !needsQuotes(value, format)) {
    return value.toString();
  }
  return quotedField(value, format.quotes);
}

QString joined(const QList<QStringView> &cells, char16_t separator) {
  qsizetype size = cells.size();
  for (const QStringView cell : cells) {
    size += cell.size();
  }
  QString text;
  text.reserve(size);
  for (qsizetype index = 0; index < cells.size(); ++index) {
    if (index > 0) {
      text.append(QChar(separator));
    }
    text.append(cells.at(index));
  }
  return text;
}

std::optional<Misfit> misfitOf(QStringView value, const CsvFormat &format) {
  if (format.quotes == CsvQuotes::None) {
    const QChar separator(separatorCharacter(format.separator));
    for (const QChar character : value) {
      if (character == separator || character == u'\r' || character == u'\n') {
        return Misfit{.kind = Misfit::Kind::NoQuotes,
                      .character = character.unicode()};
      }
    }
  }
  if (const std::optional<char32_t> character =
          unwritableCharacter(value, format.encoding)) {
    return Misfit{.kind = Misfit::Kind::Encoding, .character = *character};
  }
  return std::nullopt;
}

QString characterName(char32_t character) {
  if (character == U'\t') {
    return QCoreApplication::translate("CsvTable", "a tab");
  }
  if (character == U'\r' || character == U'\n') {
    return QCoreApplication::translate("CsvTable", "a line break");
  }
  if (QChar::isSurrogate(character) || !QChar::isPrint(character)) {
    return u"U+"_s + QString::number(static_cast<uint>(character), hexadecimal)
                         .toUpper()
                         .rightJustified(codePointDigits, u'0');
  }
  return QString::fromUcs4(&character, 1);
}

QString editMessage(Misfit misfit, CsvEncoding encoding) {
  const QString character = characterName(misfit.character);
  if (misfit.kind == Misfit::Kind::NoQuotes) {
    return QCoreApplication::translate(
               "CsvTable", "This file has no quotes, so a cell cannot hold %1")
        .arg(character);
  }
  if (!isSingleByte(encoding)) {
    return QCoreApplication::translate("CsvTable", "%1 cannot write %2")
        .arg(csvEncodingName(encoding), character);
  }
  return QCoreApplication::translate(
             "CsvTable", "%1 cannot write %2. Convert the file to UTF-8 first")
      .arg(csvEncodingName(encoding), character);
}

CsvRefusal encodingRefusal(char32_t character, CsvEncoding encoding) {
  return CsvRefusal{
      .message = editMessage(
          {.kind = Misfit::Kind::Encoding, .character = character}, encoding),
      .cell = std::nullopt};
}

QString convertMessage(Misfit misfit, CsvCell cell, CsvEncoding encoding) {
  const QString row = QString::number(cell.record + 1);
  const QString column = QString::number(cell.column + 1);
  const QString character = characterName(misfit.character);
  if (misfit.kind == Misfit::Kind::NoQuotes) {
    return QCoreApplication::translate(
               "CsvTable",
               "Row %1, column %2: with no quotes, a cell cannot hold %3")
        .arg(row, column, character);
  }
  return QCoreApplication::translate("CsvTable",
                                     "Row %1, column %2: %3 cannot write %4")
      .arg(row, column, csvEncodingName(encoding), character);
}

QString errorMessage(const CsvError &error) {
  const QString row = QString::number(error.record);
  const QString column = QString::number(error.field);
  switch (error.kind) {
  case CsvError::Kind::Encoding:
    return QCoreApplication::translate(
        "CsvTable",
        "The encoding does not match the file. Choose another encoding");
  case CsvError::Kind::OpenQuote:
    return QCoreApplication::translate(
               "CsvTable", "Row %1, column %2: the quote is not closed. Choose "
                           "another format to edit the file")
        .arg(row, column);
  case CsvError::Kind::StrayQuote:
    return QCoreApplication::translate(
               "CsvTable", "Row %1, column %2: a quote inside a field. Choose "
                           "another format to edit the file")
        .arg(row, column);
  }
  return {};
}

QString tooManyRecordsMessage() {
  return QCoreApplication::translate("CsvTable",
                                     "A table can have at most %L1 rows")
      .arg(CsvTable::maxRecords);
}

QString tooManyColumnsMessage() {
  return QCoreApplication::translate("CsvTable",
                                     "A table can have at most %L1 columns")
      .arg(CsvTable::maxColumns);
}

QList<QStringView> withColumnsInserted(QList<QStringView> cells,
                                       CsvRange columns) {
  if (cells.size() >= columns.first) {
    cells.insert(columns.first, columns.count, QStringView());
  }
  return cells;
}

QList<QStringView> withColumnsRemoved(QList<QStringView> cells,
                                      CsvRange columns) {
  if (cells.size() > columns.first) {
    cells.remove(columns.first,
                 qMin(columns.count, cells.size() - columns.first));
  }
  if (cells.isEmpty()) {
    cells.append(QStringView());
  }
  return cells;
}

// The column whose cell goes to `position` when `columns` move to
// `destination`.
qsizetype sourceColumn(qsizetype position, CsvRange columns,
                       qsizetype destination) {
  if (position >= destination && position < destination + columns.count) {
    return columns.first + position - destination;
  }
  const qsizetype low = qMin(columns.first, destination);
  const qsizetype high = qMax(columns.first, destination) + columns.count;
  if (position < low || position >= high) {
    return position;
  }
  return destination < columns.first ? position - columns.count
                                     : position + columns.count;
}

QList<QStringView> withColumnsMoved(const QList<QStringView> &cells,
                                    CsvRange columns, qsizetype destination) {
  const qsizetype width =
      qMax(cells.size(), qMax(columns.first, destination) + columns.count);
  QList<QStringView> moved;
  moved.reserve(width);
  for (qsizetype position = 0; position < width; ++position) {
    const qsizetype source = sourceColumn(position, columns, destination);
    if (source < cells.size()) {
      moved.resize(position);
      moved.append(cells.at(source));
    }
  }
  return moved;
}

QList<QStringView> withColumnCommand(QList<QStringView> cells,
                                     const CsvChange &change) {
  switch (change.kind()) {
  case CsvChange::Kind::InsertColumns:
    return withColumnsInserted(std::move(cells), change.range());
  case CsvChange::Kind::RemoveColumns:
    return withColumnsRemoved(std::move(cells), change.range());
  case CsvChange::Kind::MoveColumns:
    return withColumnsMoved(cells, change.range(), change.destination());
  default:
    return cells;
  }
}

} // namespace

CsvTable::CsvTable(QByteArrayView bytes, const CsvFormat &format)
    : m_format(format) {
  const CsvText decoded = decodeCsv(bytes, format.encoding);
  m_byteOrderMark = decoded.byteOrderMark;
  if (!decoded.valid) {
    m_error = CsvError{.kind = CsvError::Kind::Encoding};
    return;
  }
  readRecords(decoded.text);
  if (!m_error) {
    const std::expected<QByteArray, char32_t> written =
        encodeCsv(decoded.text, format.encoding, m_byteOrderMark);
    m_givesBytesBack = written.has_value() && *written == bytes;
  }
}

bool CsvTable::isWritable() const { return !m_error && m_givesBytesBack; }

QString CsvTable::readOnlyMessage() const {
  if (m_error) {
    return errorMessage(*m_error);
  }
  if (!m_givesBytesBack) {
    return QCoreApplication::translate(
               "CsvTable", "The file is not valid %1 text, so it is read-only")
        .arg(csvEncodingName(m_format.encoding));
  }
  return {};
}

qsizetype CsvTable::fieldCount(qsizetype record) const {
  if (!isRangeOf({.first = record, .count = 1}, m_records.size())) {
    return 0;
  }
  return m_records.at(record).fieldCount;
}

QString CsvTable::value(CsvCell cell) const {
  if (!isRangeOf({.first = cell.record, .count = 1}, m_records.size()) ||
      cell.column < 0) {
    return {};
  }
  const QList<CsvField> fields = fieldsOf(cell.record);
  if (cell.column >= fields.size()) {
    return {};
  }
  const CsvField field = fields.at(cell.column);
  return csvValue(
      textOf(m_records.at(cell.record)).sliced(field.start, field.length),
      m_format.quotes);
}

QString CsvTable::text() const {
  qsizetype size = 0;
  for (const CsvTableRecord &record : m_records) {
    size += record.length + lineEndText(record.lineEnd).size();
  }
  QString text;
  text.reserve(size);
  for (const CsvTableRecord &record : m_records) {
    text.append(textOf(record));
    text.append(lineEndText(record.lineEnd));
  }
  return text;
}

std::expected<QByteArray, CsvRefusal> CsvTable::bytes() const {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  return encodeCsv(text(), m_format.encoding, m_byteOrderMark)
      .transform_error([this](char32_t character) {
        return encodingRefusal(character, m_format.encoding);
      });
}

std::expected<QByteArray, CsvRefusal>
CsvTable::converted(const CsvFormat &format) const {
  if (m_error) {
    return refused(readOnlyMessage());
  }
  const bool titlesOut =
      m_format.header == CsvHeader::On && format.header == CsvHeader::Off;
  QString text;
  for (qsizetype index = titlesOut ? 1 : 0; index < m_records.size(); ++index) {
    const std::expected<QString, CsvRefusal> record =
        convertedRecord(index, format);
    if (!record) {
      return std::unexpected(record.error());
    }
    text.append(*record);
  }
  const bool byteOrderMark =
      !isSingleByte(format.encoding) && format.encoding != CsvEncoding::Utf8;
  return encodeCsv(text, format.encoding, byteOrderMark)
      .transform_error([&format](char32_t character) {
        return encodingRefusal(character, format.encoding);
      });
}

std::expected<CsvChange, CsvRefusal> CsvTable::setValue(CsvCell cell,
                                                        QStringView value) {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  if (!isRangeOf({.first = cell.record, .count = 1}, m_records.size()) ||
      !isRangeOf({.first = cell.column, .count = 1}, m_columnCount)) {
    return refused(outsideMessage());
  }
  if (value == this->value(cell)) {
    return CsvChange();
  }
  if (const std::optional<Misfit> misfit = misfitOf(value, m_format)) {
    return refused(editMessage(*misfit, m_format.encoding));
  }
  const qsizetype oldFieldCount = this->fieldCount(cell.record);
  const qsizetype firstColumn = qMin(oldFieldCount, cell.column);
  CsvChange change(CsvChange::Kind::Values, {.first = cell.record, .count = 1});
  change.m_columns = {.first = firstColumn,
                      .count = cell.column - firstColumn + 1};
  change.m_at = cell.record;
  change.m_replaced = 1;
  CommandText text;
  text.add(change.m_records, m_records.at(cell.record),
           textWithValue(cell, value), qMax(oldFieldCount, cell.column + 1));
  change.m_textSize = text.finish(change.m_records);
  keepRecordsApart(change);
  return change;
}

std::expected<CsvChange, CsvRefusal>
CsvTable::clear(const QList<qsizetype> &records,
                const QList<qsizetype> &columns) {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  if (records.isEmpty() || columns.isEmpty() ||
      !isRangeOf({.first = records.first(),
                  .count = records.last() - records.first() + 1},
                 m_records.size()) ||
      !isRangeOf({.first = columns.first(),
                  .count = columns.last() - columns.first() + 1},
                 m_columnCount)) {
    return refused(outsideMessage());
  }
  const qsizetype first = records.first();
  CsvChange change(CsvChange::Kind::Values,
                   {.first = first, .count = records.last() - first + 1});
  change.m_columns = {.first = columns.first(),
                      .count = columns.last() - columns.first() + 1};
  change.m_at = first;
  change.m_replaced = change.m_range.count;
  change.m_records.reserve(change.m_replaced);
  CommandText text;
  bool changed = false;
  qsizetype next = first;
  for (const qsizetype index : records) {
    if (index < next) {
      continue;
    }
    change.m_records.append(m_records.sliced(next, index - next));
    next = index + 1;
    if (const std::optional<QString> cleared = clearedText(index, columns)) {
      text.add(change.m_records, m_records.at(index), *cleared,
               fieldCount(index));
      changed = true;
    } else {
      change.m_records.append(m_records.at(index));
    }
  }
  if (!changed) {
    return CsvChange();
  }
  change.m_textSize = text.finish(change.m_records);
  keepRecordsApart(change);
  return change;
}

std::expected<CsvChange, CsvRefusal> CsvTable::insertRows(CsvRange rows) {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  if (rows.first < 0 || rows.first > m_records.size() || rows.count < 1) {
    return refused(outsideMessage());
  }
  if (rows.count > maxRecords - m_records.size()) {
    return refused(tooManyRecordsMessage());
  }
  QList<CsvTableRecord> record;
  CommandText text;
  text.add(record, CsvTableRecord(), pastedText({}),
           qMax(m_columnCount, qsizetype{1}));
  const qsizetype textSize = text.finish(record);
  return insertRecords(
      rows.first, QList<CsvTableRecord>(rows.count, record.first()), textSize);
}

std::expected<CsvChange, CsvRefusal>
CsvTable::paste(qsizetype place, const QList<QStringList> &rows) {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  if (place < 0 || place > m_records.size() || rows.isEmpty()) {
    return refused(outsideMessage());
  }
  if (rows.size() > maxRecords - m_records.size()) {
    return refused(tooManyRecordsMessage());
  }
  for (const QStringList &row : rows) {
    if (row.size() > maxColumns) {
      return refused(tooManyColumnsMessage());
    }
    for (const QString &value : row) {
      if (const std::optional<Misfit> misfit = misfitOf(value, m_format)) {
        return refused(editMessage(*misfit, m_format.encoding));
      }
    }
  }
  QList<CsvTableRecord> records;
  records.reserve(rows.size());
  CommandText text;
  for (const QStringList &row : rows) {
    text.add(records, CsvTableRecord(), pastedText(row),
             qMax(row.size(), m_columnCount));
  }
  const qsizetype textSize = text.finish(records);
  return insertRecords(place, std::move(records), textSize);
}

std::expected<CsvChange, CsvRefusal> CsvTable::removeRows(CsvRange rows) {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  if (!isRangeOf(rows, m_records.size())) {
    return refused(outsideMessage());
  }
  if (rows.count == m_records.size()) {
    return refused(QCoreApplication::translate(
        "CsvTable", "The last row of a table cannot go away"));
  }
  CsvChange change(CsvChange::Kind::RemoveRows, rows);
  change.m_at = rows.first;
  change.m_replaced = rows.count;
  keepRecordsApart(change);
  return change;
}

std::expected<CsvChange, CsvRefusal> CsvTable::moveRows(CsvRange rows,
                                                        qsizetype destination) {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  if (!isRangeOf(rows, m_records.size()) ||
      !isRangeOf({.first = destination, .count = rows.count},
                 m_records.size())) {
    return refused(outsideMessage());
  }
  if (destination == rows.first) {
    return CsvChange();
  }
  const qsizetype low = qMin(rows.first, destination);
  const qsizetype high = qMax(rows.first, destination) + rows.count;
  const qsizetype middle =
      destination < rows.first ? rows.first : rows.first + rows.count;
  QList<CsvTableRecord> order = m_records.sliced(low, high - low);
  std::ranges::rotate(order, order.begin() + (middle - low));
  for (qsizetype index = 0; index < order.size(); ++index) {
    if (order.at(index).lineEnd == CsvLineEnd::None &&
        low + index + 1 < m_records.size()) {
      order[index].lineEnd = lineEndAt(order, low, index);
    }
  }
  CsvChange change(CsvChange::Kind::MoveRows, rows, destination);
  change.m_at = low;
  change.m_replaced = high - low;
  change.m_records = std::move(order);
  keepRecordsApart(change);
  return change;
}

std::expected<CsvChange, CsvRefusal> CsvTable::insertColumns(CsvRange columns) {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  if (columns.first < 0 || columns.first > m_columnCount || columns.count < 1) {
    return refused(outsideMessage());
  }
  if (columns.count > maxColumns - m_columnCount) {
    return refused(tooManyColumnsMessage());
  }
  return editColumns(CsvChange(CsvChange::Kind::InsertColumns, columns));
}

std::expected<CsvChange, CsvRefusal> CsvTable::removeColumns(CsvRange columns) {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  if (!isRangeOf(columns, m_columnCount)) {
    return refused(outsideMessage());
  }
  if (columns.count == m_columnCount) {
    return refused(
        QCoreApplication::translate("CsvTable", "One column must stay"));
  }
  return editColumns(CsvChange(CsvChange::Kind::RemoveColumns, columns));
}

std::expected<CsvChange, CsvRefusal>
CsvTable::moveColumns(CsvRange columns, qsizetype destination) {
  if (!isWritable()) {
    return refused(readOnlyMessage());
  }
  if (!isRangeOf(columns, m_columnCount) ||
      !isRangeOf({.first = destination, .count = columns.count},
                 m_columnCount)) {
    return refused(outsideMessage());
  }
  if (destination == columns.first) {
    return CsvChange();
  }
  return editColumns(
      CsvChange(CsvChange::Kind::MoveColumns, columns, destination));
}

CsvChange CsvTable::apply(const CsvChange &change) {
  const bool move = isMove(change.m_kind);
  CsvChange inverse(inverseKind(change.m_kind),
                    move ? CsvRange{.first = change.m_destination,
                                    .count = change.m_range.count}
                         : change.m_range,
                    move ? change.m_range.first : 0);
  inverse.m_columns = change.m_columns;
  inverse.m_at = change.m_at;
  inverse.m_replaced = change.m_records.size();
  inverse.m_records = m_records.sliced(change.m_at, change.m_replaced);
  replaceRecords(change);
  return inverse;
}

void CsvTable::readRecords(const QString &source) {
  CsvReader reader(source, m_format.separator, m_format.quotes);
  while (const std::optional<CsvRecord> record = reader.next()) {
    m_records.append(CsvTableRecord{
        .text = source,
        .start = record->start,
        .length = record->length,
        .fieldCount = static_cast<qint32>(record->fields.size()),
        .lineEnd = lineEndOf(source, *record),
    });
    countFields(std::as_const(m_records).last(), 1);
  }
  m_error = reader.error();
}

void CsvTable::countFields(const CsvTableRecord &record, qsizetype step) {
  const auto counted = m_fieldCounts.find(record.fieldCount);
  if (counted == m_fieldCounts.end()) {
    m_fieldCounts.emplace(record.fieldCount, step);
  } else if (counted->second + step == 0) {
    m_fieldCounts.erase(counted);
  } else {
    counted->second += step;
  }
  m_columnCount =
      m_fieldCounts.empty() ? 0 : qsizetype{m_fieldCounts.rbegin()->first};
}

QStringView CsvTable::textOf(const CsvTableRecord &record) {
  return QStringView(record.text).sliced(record.start, record.length);
}

QList<CsvField> CsvTable::fieldsOf(qsizetype index) const {
  CachedFields &cached =
      m_fieldCache.at(static_cast<std::size_t>(index) % cachedRecords);
  if (cached.record != index || cached.changes != m_changes) {
    cached =
        CachedFields{.record = index,
                     .changes = m_changes,
                     .fields = fieldsIn(textOf(m_records.at(index)), m_format)};
  }
  return cached.fields;
}

QList<QStringView> CsvTable::cellsOf(qsizetype index) const {
  const QStringView text = textOf(m_records.at(index));
  const QList<CsvField> fields = fieldsOf(index);
  QList<QStringView> cells;
  cells.reserve(fields.size());
  for (const CsvField &field : fields) {
    cells.append(text.sliced(field.start, field.length));
  }
  return cells;
}

QString CsvTable::textWithValue(CsvCell cell, QStringView value) const {
  QList<QStringView> cells = cellsOf(cell.record);
  const bool quoted = cell.column < cells.size() &&
                      hasQuotes(cells.at(cell.column), m_format.quotes);
  const QString field =
      quoted ? quotedField(value, m_format.quotes) : fieldText(value, m_format);
  cells.resize(qMax(cells.size(), cell.column + 1));
  cells[cell.column] = field;
  return joined(cells, separatorCharacter(m_format.separator));
}

std::optional<QString>
CsvTable::clearedText(qsizetype index, const QList<qsizetype> &columns) const {
  const QString emptyQuoted = quotedField({}, m_format.quotes);
  QList<QStringView> cells = cellsOf(index);
  bool cleared = false;
  for (const qsizetype column : columns) {
    if (column < cells.size() &&
        !csvValue(cells.at(column), m_format.quotes).isEmpty()) {
      cells[column] = hasQuotes(cells.at(column), m_format.quotes)
                          ? QStringView(emptyQuoted)
                          : QStringView();
      cleared = true;
    }
  }
  if (!cleared) {
    return std::nullopt;
  }
  return joined(cells, separatorCharacter(m_format.separator));
}

QString CsvTable::pastedText(const QStringList &values) const {
  QStringList fields;
  fields.reserve(qMax(values.size(), m_columnCount));
  for (const QString &value : values) {
    fields.append(fieldText(value, m_format));
  }
  fields.resize(qMax(fields.size(), m_columnCount));
  return fields.join(QChar(separatorCharacter(m_format.separator)));
}

QString CsvTable::convertedNumber(const QString &value,
                                  CsvDecimal decimal) const {
  if (decimal == m_format.decimal || !isCsvNumber(value, m_format.decimal)) {
    return value;
  }
  QString number = value;
  number.replace(QChar(decimalCharacter(m_format.decimal)),
                 QChar(decimalCharacter(decimal)));
  return number;
}

std::expected<QString, CsvRefusal>
CsvTable::convertedRecord(qsizetype index, const CsvFormat &format) const {
  const QList<QStringView> cells = cellsOf(index);
  const bool titles = index == 0 && m_format.header == CsvHeader::On;
  QStringList fields;
  fields.reserve(m_columnCount);
  for (qsizetype column = 0; column < m_columnCount; ++column) {
    QString value = column < cells.size()
                        ? csvValue(cells.at(column), m_format.quotes)
                        : QString();
    if (!titles) {
      value = convertedNumber(value, format.decimal);
    }
    if (const std::optional<Misfit> misfit = misfitOf(value, format)) {
      const CsvCell cell{.record = index, .column = column};
      return std::unexpected(
          CsvRefusal{.message = convertMessage(*misfit, cell, format.encoding),
                     .cell = cell});
    }
    fields.append(fieldText(value, format));
  }
  return fields.join(QChar(separatorCharacter(format.separator))) + u'\n';
}

CsvLineEnd CsvTable::lineEndAt(const QList<CsvTableRecord> &order,
                               qsizetype first, qsizetype place) const {
  for (qsizetype index = place - 1; index >= 0; --index) {
    if (order.at(index).lineEnd != CsvLineEnd::None) {
      return order.at(index).lineEnd;
    }
  }
  for (qsizetype index = first - 1; index >= 0; --index) {
    if (m_records.at(index).lineEnd != CsvLineEnd::None) {
      return m_records.at(index).lineEnd;
    }
  }
  for (qsizetype index = place; index < order.size(); ++index) {
    if (order.at(index).lineEnd != CsvLineEnd::None) {
      return order.at(index).lineEnd;
    }
  }
  for (qsizetype index = first + order.size(); index < m_records.size();
       ++index) {
    if (m_records.at(index).lineEnd != CsvLineEnd::None) {
      return m_records.at(index).lineEnd;
    }
  }
  return CsvLineEnd::Lf;
}

CsvChange CsvTable::insertRecords(qsizetype place,
                                  QList<CsvTableRecord> records,
                                  qsizetype textSize) const {
  const CsvLineEnd lineEnd = lineEndAt({}, place, 0);
  for (CsvTableRecord &record : records) {
    record.lineEnd = lineEnd;
  }
  CsvChange change(CsvChange::Kind::InsertRows,
                   {.first = place, .count = records.size()});
  change.m_at = place;
  if (place > 0 && m_records.at(place - 1).lineEnd == CsvLineEnd::None) {
    CsvTableRecord last = m_records.at(place - 1);
    last.lineEnd = lineEnd;
    records.prepend(last);
    change.m_at = place - 1;
    change.m_replaced = 1;
  }
  change.m_records = std::move(records);
  change.m_textSize = textSize;
  keepRecordsApart(change);
  return change;
}

CsvChange CsvTable::editColumns(CsvChange change) const {
  const char16_t separator = separatorCharacter(m_format.separator);
  change.m_at = 0;
  change.m_replaced = m_records.size();
  change.m_records.reserve(m_records.size());
  CommandText text;
  for (qsizetype index = 0; index < m_records.size(); ++index) {
    const QList<QStringView> cells = withColumnCommand(cellsOf(index), change);
    const QString joinedCells = joined(cells, separator);
    const CsvTableRecord &record = m_records.at(index);
    if (joinedCells == textOf(record)) {
      change.m_records.append(record);
    } else {
      text.add(change.m_records, record, joinedCells, cells.size());
    }
  }
  change.m_textSize = text.finish(change.m_records);
  keepRecordsApart(change);
  return change;
}

void CsvTable::keepRecordsApart(CsvChange &change) const {
  CsvLineEnd previous = change.m_at > 0 ? m_records.at(change.m_at - 1).lineEnd
                                        : CsvLineEnd::None;
  for (CsvTableRecord &record : change.m_records) {
    record.lineEnd = lineEndApart(record, previous);
    previous = record.lineEnd;
  }
  const qsizetype next = change.m_at + change.m_replaced;
  if (next == m_records.size()) {
    return;
  }
  CsvTableRecord record = m_records.at(next);
  const CsvLineEnd lineEnd = lineEndApart(record, previous);
  if (lineEnd != record.lineEnd) {
    record.lineEnd = lineEnd;
    change.m_records.append(record);
    ++change.m_replaced;
  }
}

void CsvTable::replaceRecords(const CsvChange &change) {
  for (qsizetype index = change.m_at; index < change.m_at + change.m_replaced;
       ++index) {
    countFields(m_records.at(index), -1);
  }
  for (const CsvTableRecord &record : change.m_records) {
    countFields(record, 1);
  }
  ++m_changes;
  const qsizetype added = change.m_records.size() - change.m_replaced;
  if (added > 0) {
    m_records.insert(change.m_at + change.m_replaced, added, CsvTableRecord());
  } else if (added < 0) {
    m_records.remove(change.m_at + change.m_records.size(), -added);
  }
  std::ranges::copy(change.m_records, m_records.begin() + change.m_at);
}
