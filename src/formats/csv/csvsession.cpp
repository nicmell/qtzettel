#include "csvsession.h"

#include "csvdetector.h"
#include "csvdocumentformat.h"
#include "csvencoding.h"
#include "csvformat.h"
#include "fileoperations.h"

#include <QChar>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QItemSelection>
#include <QJsonObject>
#include <QJsonValue>
#include <QLocale>
#include <QModelIndexList>
#include <QScopeGuard>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <ranges>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

using ReadResult = std::optional<std::shared_ptr<CsvRead>>;

constexpr std::array allEncodings{
    CsvEncoding::Utf8,    CsvEncoding::Utf16Le, CsvEncoding::Utf16Be,
    CsvEncoding::Utf32Le, CsvEncoding::Utf32Be, CsvEncoding::Windows1252,
    CsvEncoding::Latin1,
};
constexpr std::array allSeparators{CsvSeparator::Comma, CsvSeparator::Semicolon,
                                   CsvSeparator::Tab, CsvSeparator::Pipe};
constexpr std::array allQuotes{CsvQuotes::Doubled, CsvQuotes::Backslash,
                               CsvQuotes::None};
constexpr std::array allDecimals{CsvDecimal::Point, CsvDecimal::Comma};

QString csvFormatId() { return CsvDocumentFormat().id(); }

// The value of `values` whose number is `value`.
template <typename Value, std::size_t Count>
std::optional<Value> enumValue(const std::array<Value, Count> &values,
                               int value) {
  const auto found = std::ranges::find(
      values, value, [](Value item) { return static_cast<int>(item); });
  return found == values.end() ? std::nullopt : std::optional(*found);
}

// The names of the parts of a format in the document state of LocalState.
QString encodingKey(CsvEncoding encoding) {
  switch (encoding) {
  case CsvEncoding::Utf8:
    return u"UTF-8"_s;
  case CsvEncoding::Utf16Le:
    return u"UTF-16LE"_s;
  case CsvEncoding::Utf16Be:
    return u"UTF-16BE"_s;
  case CsvEncoding::Utf32Le:
    return u"UTF-32LE"_s;
  case CsvEncoding::Utf32Be:
    return u"UTF-32BE"_s;
  case CsvEncoding::Windows1252:
    return u"windows-1252"_s;
  case CsvEncoding::Latin1:
    return u"ISO-8859-1"_s;
  }
  return {};
}

QString separatorKey(CsvSeparator separator) {
  return QChar(separatorCharacter(separator));
}

QString quotesKey(CsvQuotes quotes) {
  switch (quotes) {
  case CsvQuotes::Doubled:
    return u"\"\""_s;
  case CsvQuotes::Backslash:
    return u"\\\""_s;
  case CsvQuotes::None:
    return u"none"_s;
  }
  return {};
}

QString decimalKey(CsvDecimal decimal) {
  return QChar(decimalCharacter(decimal));
}

// The value of `values` that `keyOf` names `key`.
template <typename Value, std::size_t Count>
std::optional<Value> valueNamed(const std::array<Value, Count> &values,
                                QString (*keyOf)(Value),
                                const QJsonValue &key) {
  const auto found = std::ranges::find(values, key.toString(), keyOf);
  return found == values.end() ? std::nullopt : std::optional(*found);
}

QJsonObject stateOf(const CsvFormat &format) {
  return {
      {u"encoding"_s, encodingKey(format.encoding)},
      {u"separator"_s, separatorKey(format.separator)},
      {u"quotes"_s, quotesKey(format.quotes)},
      {u"decimal"_s, decimalKey(format.decimal)},
      {u"header"_s, format.header == CsvHeader::On},
  };
}

// The format that the user chose for a file, from its document state.
std::optional<CsvFormat> keptFormatIn(const QJsonObject &state) {
  const auto encoding =
      valueNamed(allEncodings, encodingKey, state.value(u"encoding"));
  const auto separator =
      valueNamed(allSeparators, separatorKey, state.value(u"separator"));
  const auto quotes = valueNamed(allQuotes, quotesKey, state.value(u"quotes"));
  const auto decimal =
      valueNamed(allDecimals, decimalKey, state.value(u"decimal"));
  const QJsonValue header = state.value(u"header");
  if (!encoding || !separator || !quotes || !decimal || !header.isBool()) {
    return std::nullopt;
  }
  return CsvFormat{.encoding = *encoding,
                   .separator = *separator,
                   .quotes = *quotes,
                   .decimal = *decimal,
                   .header = header.toBool() ? CsvHeader::On : CsvHeader::Off};
}

QString separatorName(CsvSeparator separator) {
  return separator == CsvSeparator::Tab ? CsvSession::tr("Tab")
                                        : separatorKey(separator);
}

QString quotesName(CsvQuotes quotes) {
  switch (quotes) {
  case CsvQuotes::Doubled:
    return CsvSession::tr("Quotes: \"\"");
  case CsvQuotes::Backslash:
    return CsvSession::tr("Quotes: \\\"");
  case CsvQuotes::None:
    return CsvSession::tr("No quotes");
  }
  return {};
}

// C33: writes the copy of "Convert…" as `name` in `folder`, and refuses a
// name in use.
std::expected<QString, QString> writeCopy(DocumentWork &work,
                                          const QString &folder,
                                          const QString &name,
                                          const QByteArray &bytes) {
  const auto listed = work.files->list(folder);
  if (!listed) {
    return std::unexpected(listed.error());
  }
  for (const auto &entry : *listed) {
    if (entry.fileName().compare(name, Qt::CaseInsensitive) == 0) {
      return std::unexpected(
          CsvSession::tr("%1 exists. Give the copy another name").arg(name));
    }
  }
  auto created = work.files->create(folder, name, bytes);
  if (created) {
    work.written.append(*created);
  }
  return created;
}

QVariantMap choice(const QString &text, int value) {
  return {{u"text"_s, text}, {u"value"_s, value}};
}

// How readOn() reads a file.
struct ReadPlan {
  // The file on the disk.
  QFileInfo localFile;
  // None: the format that the user chose for the file, else the one of the
  // detection.
  std::optional<CsvFormat> format;
  // Keeps `format` for the path, for the next open.
  bool keep = false;
  // The bytes of the last save: a file that holds them gets no table.
  std::optional<QByteArray> known;
};

// The file at `path`, read as `plan` says. None when the repository is no
// longer open: the workspace closed the document.
std::expected<ReadResult, QString>
readOn(DocumentWork &work, const QString &path, const ReadPlan &plan) {
  if (work.index == nullptr || work.state == nullptr) {
    return std::nullopt;
  }
  auto read = std::make_shared<CsvRead>();
  read->size = plan.localFile.size();
  if (read->size > CsvSession::maxBytes) {
    read->tooLarge = true;
    return read;
  }
  auto content = work.files->read(path);
  if (!content) {
    return std::unexpected(content.error());
  }
  read->stamp = content->stamp;
  read->bytes = std::move(content->bytes);
  read->size = read->bytes.size();
  if (plan.known && read->bytes == *plan.known) {
    return read;
  }
  if (plan.format) {
    read->table.emplace(read->bytes, *plan.format);
    // In the task of the read: keptFormatGoesWithARename.
    if (plan.keep) {
      read->keepError =
          work.state->setDocumentState(path, stateOf(*plan.format))
              .error_or(QString());
    }
    return read;
  }
  const std::optional<CsvFormat> kept =
      keptFormatIn(work.state->documentState(path).value_or(QJsonObject()));
  if (kept) {
    read->table.emplace(read->bytes, *kept);
    if (!read->table->error()) {
      return read;
    }
    // Best effort: while the format stays, each open parses the file twice.
    std::ignore = work.state->setDocumentState(path, QJsonObject());
  }
  read->table.emplace(read->bytes, detectCsvFormat(read->bytes));
  return read;
}

} // namespace

CsvSession::CsvSession(QObject *parent) : QObject(parent) {
  m_saver.setBytes([this]() -> std::optional<QByteArray> {
    if (m_tooLarge) {
      return std::nullopt;
    }
    auto bytes = m_model.table().bytes();
    return bytes ? std::optional(*std::move(bytes)) : std::nullopt;
  });
  m_saver.setEndInput([this] { std::ignore = putCell(); });
  connect(&m_saver, &DocumentSaver::stateChanged, this,
          &CsvSession::statusChanged);
  connect(&m_saver, &DocumentSaver::failed, this, &CsvSession::failed);
  connect(&m_saver, &DocumentSaver::notified, this, &CsvSession::notified);
  connect(&m_saver, &DocumentSaver::settled, this, [this] {
    if (m_formatSaving) {
      settleFormatSave();
    }
    readAgainIfWaiting();
  });
  connect(&m_model, &CsvTableModel::historyChanged, this, [this] {
    if (!m_reading) {
      m_saver.changed(true);
    }
    Q_EMIT historyChanged();
  });
  connect(&m_model, &CsvTableModel::refused, this,
          [this](const QString &message) { m_refusal = message; });
  connect(&m_selection, &QItemSelectionModel::currentChanged, this,
          &CsvSession::currentChanged);
  connect(&m_model, &QAbstractItemModel::rowsInserted, this,
          &CsvSession::countsChanged);
  connect(&m_model, &QAbstractItemModel::rowsRemoved, this,
          &CsvSession::countsChanged);
  connect(&m_model, &QAbstractItemModel::columnsInserted, this,
          &CsvSession::countsChanged);
  connect(&m_model, &QAbstractItemModel::columnsRemoved, this,
          &CsvSession::countsChanged);
  connect(&m_model, &QAbstractItemModel::modelReset, this,
          &CsvSession::countsChanged);
  connect(&m_model, &QAbstractItemModel::modelReset, this, [this] {
    m_lineKind = CsvSelection::Kind::None;
    Q_EMIT currentCellChanged();
  });
}

Workspace *CsvSession::workspace() const { return m_workspace; }

void CsvSession::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  // The saver gets documentChanged before the session.
  m_saver.setWorkspace(workspace);
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this,
            &CsvSession::documentChanged);
  }
  Q_EMIT workspaceChanged();
  if (m_workspace && !m_workspace->documentPath().isEmpty()) {
    documentChanged();
  }
}

AppConfiguration *CsvSession::configuration() const { return m_configuration; }

void CsvSession::setConfiguration(AppConfiguration *configuration) {
  if (configuration == m_configuration) {
    return;
  }
  m_configuration = configuration;
  m_saver.setConfiguration(configuration);
  Q_EMIT configurationChanged();
}

CsvTableModel *CsvSession::model() { return &m_model; }

QItemSelectionModel *CsvSession::selection() { return &m_selection; }

QString CsvSession::path() const { return m_path; }

int CsvSession::encoding() const {
  return static_cast<int>(shownFormat().encoding);
}

void CsvSession::setEncoding(int encoding) {
  if (const auto value = enumValue(allEncodings, encoding)) {
    CsvFormat format = shownFormat();
    format.encoding = *value;
    changeFormat(format);
  }
}

int CsvSession::separator() const {
  return static_cast<int>(shownFormat().separator);
}

void CsvSession::setSeparator(int separator) {
  if (const auto value = enumValue(allSeparators, separator)) {
    CsvFormat format = shownFormat();
    format.separator = *value;
    changeFormat(format);
  }
}

int CsvSession::quotes() const {
  return static_cast<int>(shownFormat().quotes);
}

void CsvSession::setQuotes(int quotes) {
  if (const auto value = enumValue(allQuotes, quotes)) {
    CsvFormat format = shownFormat();
    format.quotes = *value;
    changeFormat(format);
  }
}

int CsvSession::decimal() const {
  return static_cast<int>(shownFormat().decimal);
}

void CsvSession::setDecimal(int decimal) {
  if (const auto value = enumValue(allDecimals, decimal)) {
    CsvFormat format = shownFormat();
    format.decimal = *value;
    changeFormat(format);
  }
}

bool CsvSession::hasHeader() const {
  return shownFormat().header == CsvHeader::On;
}

void CsvSession::setHeader(bool header) {
  CsvFormat format = shownFormat();
  format.header = header ? CsvHeader::On : CsvHeader::Off;
  changeFormat(format);
}

bool CsvSession::isChangingFormat() const { return m_newFormat.has_value(); }

QVariantList CsvSession::encodings() const {
  const CsvEncoding shown = shownFormat().encoding;
  const bool bigEndian =
      shown == CsvEncoding::Utf16Be || shown == CsvEncoding::Utf32Be;
  const CsvEncoding utf16 =
      bigEndian ? CsvEncoding::Utf16Be : CsvEncoding::Utf16Le;
  const CsvEncoding utf32 =
      bigEndian ? CsvEncoding::Utf32Be : CsvEncoding::Utf32Le;
  return {
      choice(csvEncodingName(CsvEncoding::Utf8),
             static_cast<int>(CsvEncoding::Utf8)),
      choice(shown == utf16 ? csvEncodingName(utf16) : u"UTF-16"_s,
             static_cast<int>(utf16)),
      choice(shown == utf32 ? csvEncodingName(utf32) : u"UTF-32"_s,
             static_cast<int>(utf32)),
      choice(csvEncodingName(CsvEncoding::Windows1252),
             static_cast<int>(CsvEncoding::Windows1252)),
      choice(csvEncodingName(CsvEncoding::Latin1),
             static_cast<int>(CsvEncoding::Latin1)),
  };
}

QVariantList CsvSession::separators() {
  QVariantList choices;
  choices.reserve(allSeparators.size());
  for (const CsvSeparator separator : allSeparators) {
    choices.append(choice(tr("Separator: %1").arg(separatorName(separator)),
                          static_cast<int>(separator)));
  }
  return choices;
}

QVariantList CsvSession::quoteStyles() {
  QVariantList choices;
  choices.reserve(allQuotes.size());
  for (const CsvQuotes quotes : allQuotes) {
    choices.append(choice(quotesName(quotes), static_cast<int>(quotes)));
  }
  return choices;
}

QVariantList CsvSession::decimalSigns() {
  QVariantList choices;
  choices.reserve(allDecimals.size());
  for (const CsvDecimal decimal : allDecimals) {
    choices.append(choice(tr("Decimal: %1").arg(decimalKey(decimal)),
                          static_cast<int>(decimal)));
  }
  return choices;
}

QString CsvSession::formatSummary() const {
  const CsvFormat format = shownFormat();
  QStringList parts{separatorName(format.separator),
                    csvEncodingName(format.encoding)};
  if (format.header == CsvHeader::On) {
    parts.append(tr("Header"));
  }
  return parts.join(u" · "_s);
}

QString CsvSession::counts() const {
  if (m_path.isEmpty() || m_tooLarge) {
    return {};
  }
  return CsvDocumentFormat::countsText(m_model.columnCount(),
                                       m_model.rowCount());
}

QString CsvSession::formatText() const {
  const CsvFormat format = shownFormat();
  return QStringList{csvEncodingName(format.encoding),
                     tr("Separator: %1").arg(separatorName(format.separator)),
                     quotesName(format.quotes),
                     tr("Decimal: %1").arg(decimalKey(format.decimal)),
                     format.header == CsvHeader::On ? tr("Header")
                                                    : tr("No header")}
      .join(u" · "_s);
}

QString CsvSession::convertedName() const {
  if (m_path.isEmpty()) {
    return {};
  }
  return QFileInfo(nameOf(m_path)).completeBaseName() + u"-converted.csv"_s;
}

QVariantMap CsvSession::convertedFormat() const {
  return {{u"encoding"_s, static_cast<int>(CsvEncoding::Utf8)},
          {u"separator"_s, static_cast<int>(CsvSeparator::Comma)},
          {u"quotes"_s, static_cast<int>(CsvQuotes::Doubled)},
          {u"decimal"_s, static_cast<int>(CsvDecimal::Point)},
          {u"header"_s, hasHeader()}};
}

bool CsvSession::hasCurrent() const {
  return m_selection.currentIndex().isValid();
}

void CsvSession::selectForMenu(int row, int column) {
  const QModelIndex current = m_selection.currentIndex();
  if (row < 0 && column >= 0 && column < m_model.columnCount()) {
    if (m_lineKind != CsvSelection::Kind::Columns ||
        !m_selection.isColumnSelected(column)) {
      selectLine(Qt::Horizontal, column, Qt::NoModifier);
    } else {
      keepLinesAt(m_model.index(std::max(current.row(), 0), column));
    }
  } else if (column < 0 && row >= 0 && row < m_model.rowCount()) {
    if (m_lineKind != CsvSelection::Kind::Rows ||
        !m_selection.isRowSelected(row)) {
      selectLine(Qt::Vertical, row, Qt::NoModifier);
    } else {
      keepLinesAt(m_model.index(row, std::max(current.column(), 0)));
    }
  } else if (!m_selection.isSelected(m_model.index(row, column))) {
    setCurrent(row, column);
  } else {
    // A command that the lines do not give, such as a new column, takes the
    // cell of the menu.
    keepLinesAt(m_model.index(row, column));
  }
}

void CsvSession::keepLinesAt(const QModelIndex &index) {
  m_selectingLines = true;
  m_selection.setCurrentIndex(index, QItemSelectionModel::NoUpdate);
  m_selectingLines = false;
}

void CsvSession::openCurrent() {
  if (!readyForCommand()) {
    return;
  }
  const QModelIndex current = m_selection.currentIndex();
  if (m_lineKind == CsvSelection::Kind::Columns && hasHeader()) {
    const QModelIndexList columns = m_selection.selectedColumns();
    if (!columns.isEmpty()) {
      openCell(-1,
               current.isValid() ? current.column() : columns.first().column());
      return;
    }
  }
  if (current.isValid()) {
    openCell(current.row(), current.column());
  }
}

void CsvSession::addRowAbove() { run(&CsvTableModel::addRowAbove); }

void CsvSession::addRowBelow() { run(&CsvTableModel::addRowBelow); }

void CsvSession::deleteRows() { run(&CsvTableModel::deleteRows); }

void CsvSession::moveRowsUp() { run(&CsvTableModel::moveRowsUp); }

void CsvSession::moveRowsDown() { run(&CsvTableModel::moveRowsDown); }

void CsvSession::addColumnLeft() { run(&CsvTableModel::addColumnLeft); }

void CsvSession::addColumnRight() { run(&CsvTableModel::addColumnRight); }

void CsvSession::deleteColumns() { run(&CsvTableModel::deleteColumns); }

void CsvSession::moveColumnsLeft() { run(&CsvTableModel::moveColumnsLeft); }

void CsvSession::moveColumnsRight() { run(&CsvTableModel::moveColumnsRight); }

void CsvSession::clear() { run(&CsvTableModel::clear); }

void CsvSession::copy() {
  if (commitCell()) {
    QGuiApplication::clipboard()->setText(
        m_model.copy(selected(), m_selection.currentIndex()));
  }
}

void CsvSession::cut() {
  if (readyForCommand()) {
    QGuiApplication::clipboard()->setText(
        m_model.copy(selected(), m_selection.currentIndex()));
    m_model.clear(selected(), m_selection.currentIndex());
  }
}

void CsvSession::paste() {
  if (readyForCommand()) {
    select(m_model.paste(QGuiApplication::clipboard()->text(), selected(),
                         m_selection.currentIndex()));
  }
}

void CsvSession::undo() {
  if (readyForCommand()) {
    select(m_model.undo());
    readAgainIfWaiting();
  }
}

void CsvSession::redo() {
  if (readyForCommand()) {
    select(m_model.redo());
    readAgainIfWaiting();
  }
}

void CsvSession::selectAll() {
  if (!commitCell() || m_model.rowCount() == 0) {
    return;
  }
  QList<int> rows(m_model.rowCount());
  std::ranges::copy(std::views::iota(0, m_model.rowCount()), rows.begin());
  select({.kind = CsvSelection::Kind::Rows, .items = rows});
}

void CsvSession::renameColumn() {
  const QModelIndex current = m_selection.currentIndex();
  if (hasHeader() && current.isValid() && readyForCommand()) {
    openCell(-1, current.column());
  }
}

void CsvSession::convert(const QVariantMap &format, const QString &fileName) {
  const auto encoding =
      enumValue(allEncodings, format.value(u"encoding"_s).toInt());
  const auto separator =
      enumValue(allSeparators, format.value(u"separator"_s).toInt());
  const auto quotes = enumValue(allQuotes, format.value(u"quotes"_s).toInt());
  const auto decimal =
      enumValue(allDecimals, format.value(u"decimal"_s).toInt());
  QString name = fileName.trimmed();
  if (!m_workspace || m_path.isEmpty() || m_tooLarge ||
      m_model.table().error() || !encoding || !separator || !quotes ||
      !decimal || name.isEmpty() || name.contains(u'/') || !commitCell()) {
    Q_EMIT convertFailed(tr("This table cannot be converted now"));
    return;
  }
  if (!name.endsWith(u".csv"_s, Qt::CaseInsensitive)) {
    name += u".csv"_s;
  }
  const CsvFormat target{.encoding = *encoding,
                         .separator = *separator,
                         .quotes = *quotes,
                         .decimal = *decimal,
                         .header = format.value(u"header"_s).toBool()
                                       ? CsvHeader::On
                                       : CsvHeader::Off};
  const std::expected<QByteArray, CsvRefusal> copy =
      m_model.table().converted(target);
  if (!copy) {
    Q_EMIT convertFailed(refusalOf(copy.error()));
    return;
  }
  m_workspace
      ->work<QString>(
          m_saver.file().repository,
          [folder = parentOf(m_path), name, bytes = *copy](
              DocumentWork &work) -> std::expected<QString, QString> {
            return writeCopy(work, folder, name, bytes);
          })
      .then(this, [this](const std::expected<QString, QString> &written) {
        if (written) {
          Q_EMIT converted(*written);
        } else {
          Q_EMIT convertFailed(written.error());
        }
      });
}

bool CsvSession::isReadOnly() const {
  return m_path.isEmpty() || m_tooLarge || m_opening ||
         m_newFormat.has_value() || !m_model.table().isWritable();
}

QString CsvSession::error() const {
  return m_tooLarge ? QString() : m_model.table().readOnlyMessage();
}

QString CsvSession::status() const {
  switch (m_saver.state()) {
  case DocumentSaver::State::Changed:
    return tr("Edited");
  case DocumentSaver::State::Saving:
    return tr("Saving");
  case DocumentSaver::State::Conflict:
    return tr("Conflict");
  case DocumentSaver::State::Error:
    return tr("Not saved");
  case DocumentSaver::State::Clean:
    break;
  }
  return m_path.isEmpty() || m_tooLarge ? QString() : tr("Saved");
}

bool CsvSession::isTooLarge() const { return m_tooLarge; }

QString CsvSession::tooLargeMessage() const {
  if (!m_tooLarge) {
    return {};
  }
  const QLocale locale;
  return tr("This table is %1, and the app opens tables up to %2. Open it in "
            "another app.")
      .arg(locale.formattedDataSize(m_size),
           locale.formattedDataSize(maxBytes));
}

QString CsvSession::typed() const { return m_typed; }

void CsvSession::setTyped(const QString &typed) {
  if (!m_cellOpen || typed == m_typed) {
    return;
  }
  m_typed = typed;
  Q_EMIT typedChanged();
  if (!m_cellError.isEmpty()) {
    m_cellError.clear();
    Q_EMIT cellErrorChanged();
  }
}

bool CsvSession::isCellOpen() const { return m_cellOpen; }

int CsvSession::openRow() const { return m_openRow; }

int CsvSession::openColumn() const { return m_openColumn; }

QString CsvSession::cellError() const { return m_cellError; }

bool CsvSession::canUndo() const { return m_model.canUndo(); }

bool CsvSession::canRedo() const { return m_model.canRedo(); }

QFont CsvSession::font() const { return m_font; }

void CsvSession::setFont(const QFont &font) {
  if (font == m_font) {
    return;
  }
  m_font = font;
  Q_EMIT fontChanged();
  measureColumns();
}

qreal CsvSession::cellPadding() const { return m_cellPadding; }

void CsvSession::setCellPadding(qreal padding) {
  if (qFuzzyCompare(padding, m_cellPadding)) {
    return;
  }
  m_cellPadding = padding;
  Q_EMIT fontChanged();
  measureColumns();
}

QList<double> CsvSession::columnWidths() const { return m_columnWidths; }

void CsvSession::openCell(int row, int column) {
  if (m_cellOpen && row == m_openRow && column == m_openColumn) {
    return;
  }
  const bool title =
      row == -1 && m_model.table().format().header == CsvHeader::On;
  if (isReadOnly() || column < 0 || column >= m_model.columnCount() ||
      (!title && (row < 0 || row >= m_model.rowCount()))) {
    return;
  }
  // A change of the current cell leaves the open one.
  if (!title) {
    m_selection.setCurrentIndex(m_model.index(row, column),
                                QItemSelectionModel::NoUpdate);
  }
  leaveCell();
  m_cellOpen = true;
  m_openRow = row;
  m_openColumn = column;
  m_typed = valueOf(row, column);
  m_cellError.clear();
  Q_EMIT openCellChanged();
  Q_EMIT typedChanged();
  Q_EMIT cellErrorChanged();
}

bool CsvSession::commitCell() {
  if (!putAndCloseCell()) {
    return false;
  }
  // The text was the value, so the table may hold the saved bytes again.
  readAgainIfWaiting();
  return true;
}

bool CsvSession::putAndCloseCell() {
  if (!putCell()) {
    return false;
  }
  closeCell();
  return true;
}

bool CsvSession::putCell() {
  if (!m_cellOpen || m_typed == valueOf(m_openRow, m_openColumn)) {
    return true;
  }
  m_refusal.clear();
  const bool taken =
      m_openRow < 0
          ? m_model.setHeaderData(m_openColumn, Qt::Horizontal, m_typed)
          : m_model.setData(m_model.index(m_openRow, m_openColumn), m_typed);
  if (!taken) {
    m_cellError =
        m_refusal.isEmpty() ? tr("The table cannot take this text") : m_refusal;
    Q_EMIT cellErrorChanged();
    return false;
  }
  return true;
}

void CsvSession::dropCell() {
  closeCell();
  readAgainIfWaiting();
}

void CsvSession::setCurrent(int row, int column) {
  const QModelIndex index = m_model.index(row, column);
  if (index.isValid()) {
    m_selection.setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
    m_lineKind = CsvSelection::Kind::None;
  }
}

void CsvSession::selectLine(Qt::Orientation orientation, int index,
                            Qt::KeyboardModifiers modifiers) {
  const bool rows = orientation == Qt::Vertical;
  const int count = rows ? m_model.rowCount() : m_model.columnCount();
  if (index < 0 || index >= count) {
    return;
  }
  const QModelIndex current = m_selection.currentIndex();
  const QModelIndex cell =
      rows ? m_model.index(index, std::max(current.column(), 0))
           : m_model.index(std::max(current.row(), 0), index);
  const QItemSelectionModel::SelectionFlags line =
      rows ? QItemSelectionModel::Rows : QItemSelectionModel::Columns;
  m_selectingLines = true;
  m_lineKind = rows ? CsvSelection::Kind::Rows : CsvSelection::Kind::Columns;
  const auto done = qScopeGuard([this] { m_selectingLines = false; });
  if (modifiers.testFlag(Qt::ShiftModifier)) {
    const int first = std::min(m_anchor, index);
    const int last = std::max(m_anchor, index);
    const QModelIndex firstCell =
        rows ? m_model.index(first, 0) : m_model.index(0, first);
    const QModelIndex lastCell =
        rows ? m_model.index(last, 0) : m_model.index(0, last);
    m_selection.select(QItemSelection(firstCell, lastCell),
                       QItemSelectionModel::ClearAndSelect | line);
    m_selection.setCurrentIndex(cell, QItemSelectionModel::NoUpdate);
    return;
  }
  m_anchor = index;
  m_selection.setCurrentIndex(cell,
                              (modifiers.testFlag(Qt::ControlModifier)
                                   ? QItemSelectionModel::Toggle
                                   : QItemSelectionModel::ClearAndSelect) |
                                  line);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void CsvSession::moveCurrent(int rows, int columns) {
  const QModelIndex current = m_selection.currentIndex();
  if (!current.isValid()) {
    return;
  }
  const int row = std::clamp(current.row() + rows, 0, m_model.rowCount() - 1);
  const int column =
      std::clamp(current.column() + columns, 0, m_model.columnCount() - 1);
  m_selection.setCurrentIndex(m_model.index(row, column),
                              QItemSelectionModel::NoUpdate);
}

void CsvSession::save() { m_saver.save(); }

void CsvSession::showInFolder() {
  if (!m_workspace || m_path.isEmpty()) {
    return;
  }
  const QUrl folder = m_workspace->fileUrl(parentOf(m_path));
  if (!QDesktopServices::openUrl(folder)) {
    Q_EMIT failed(tr("No app opens %1").arg(folder.toLocalFile()));
  }
}

void CsvSession::documentChanged() {
  if (m_workspace->documentLoad() != m_load) {
    stopFormatChange();
  }
  const QString path = m_workspace->documentPath();
  if (!path.isEmpty() && m_workspace->documentFormat() == csvFormatId()) {
    read(m_workspace->documentLoad(), path);
    return;
  }
  // A close, or a document of another format.
  ++m_read;
  take(m_workspace->documentLoad(), {}, {}, std::make_shared<CsvRead>());
}

void CsvSession::read(int load, const QString &path) {
  const bool again = load == m_load && !m_tooLarge && !m_path.isEmpty();
  if (load != m_load && !m_opening) {
    // The save of the workspace put the text of the open cell into the table,
    // or the table refused it: the cell keeps its value, with a message.
    putOrDropCell();
    m_opening = true;
    Q_EMIT readOnlyChanged();
  }
  const ReadRequest request{
      .number = ++m_read,
      .load = load,
      .repository = QUuid::fromString(m_workspace->repositoryId()),
      .path = path,
      .newFormat = again && m_newFormat.has_value() && !m_formatSaving,
  };
  // A read again keeps the format of the table.
  ReadPlan plan{.localFile =
                    QFileInfo(m_workspace->fileUrl(path).toLocalFile()),
                .format = std::nullopt,
                .keep = false,
                .known = std::nullopt};
  if (request.newFormat) {
    plan.format = m_newFormat;
    plan.keep = true;
  } else if (again) {
    plan.format = m_model.table().format();
    plan.known = m_saver.file().bytes;
  }
  m_workspace
      ->work<ReadResult>(
          request.repository,
          [path, plan](DocumentWork &work) { return readOn(work, path, plan); })
      .then(this,
            [this, request](const std::expected<ReadResult, QString> &result) {
              answer(request, result);
            });
}

void CsvSession::answer(const ReadRequest &request,
                        const std::expected<ReadResult, QString> &result) {
  if (request.number != m_read) {
    return;
  }
  if (!result) {
    Q_EMIT failed(result.error());
    if (request.newFormat) {
      stopFormatChange();
    }
    // The grid keeps the table that it shows.
    if (request.load != m_load) {
      m_opening = false;
      Q_EMIT readOnlyChanged();
      if (m_workspace) {
        m_workspace->cancelOpen(request.load);
      }
    }
    return;
  }
  if (!*result) {
    return;
  }
  const std::shared_ptr<CsvRead> &read = **result;
  if (request.load != m_load || read->tooLarge || m_tooLarge) {
    take(request.load, request.repository, request.path, read);
    return;
  }
  m_path = request.path;
  if (request.newFormat && m_newFormat && read->table) {
    CsvTable table = *std::move(read->table);
    read->table.reset();
    showNewFormat(read, std::move(table));
    return;
  }
  follow(read);
}

void CsvSession::take(int load, QUuid repository, const QString &path,
                      const std::shared_ptr<CsvRead> &read) {
  // The saver put the text of the open cell into the table that it saved.
  if (load != m_load) {
    putOrDropCell();
  }
  closeCell();
  m_newFormat.reset();
  m_formatSaving = false;
  m_load = load;
  const bool newPath = path != m_path;
  m_path = path;
  m_tooLarge = read->tooLarge;
  m_size = read->size;
  m_readWaits = false;
  m_opening = false;
  showTable(read->table ? *std::move(read->table)
                        : CsvTable(QByteArrayView(), CsvFormat()));
  read->table.reset();
  m_saver.setDocument(load,
                      {.repository = repository,
                       .path = m_tooLarge ? QString() : path,
                       .stamp = read->stamp,
                       .bytes = read->bytes},
                      std::make_shared<SaveChain>());
  measureColumns();
  emitFormatChanged();
  Q_EMIT readOnlyChanged();
  Q_EMIT statusChanged();
  if (newPath) {
    Q_EMIT pathChanged();
  }
  Q_EMIT loaded(true);
}

void CsvSession::follow(const std::shared_ptr<CsvRead> &read) {
  // The session keeps no second table.
  std::optional<CsvTable> table = std::exchange(read->table, std::nullopt);
  if (m_saver.file().path.isEmpty()) {
    return;
  }
  if (m_saver.isSaving()) {
    m_readWaits = true;
    return;
  }
  if (read->bytes == m_saver.file().bytes) {
    m_readWaits = false;
    m_saver.takeRead(read->stamp, read->bytes);
    return;
  }
  // NOTE-19: the next save makes a conflict copy.
  if (hasUnsavedEdit()) {
    m_readWaits = true;
    return;
  }
  m_readWaits = false;
  if (!table) {
    this->read(m_load, m_path);
    return;
  }
  showAgain(*std::move(table), *read);
}

void CsvSession::readAgainIfWaiting() {
  if (!m_readWaits || !m_workspace) {
    return;
  }
  // The read of the next document replaces the one that waits.
  if (m_opening || m_workspace->documentLoad() != m_load) {
    m_readWaits = false;
    return;
  }
  if (!m_newFormat && !m_saver.isSaving() && !hasUnsavedEdit()) {
    m_readWaits = false;
    read(m_load, m_path);
  }
}

void CsvSession::showAgain(CsvTable table, const CsvRead &read) {
  const QModelIndex current = m_selection.currentIndex();
  closeCell();
  showTable(std::move(table));
  m_saver.takeRead(read.stamp, read.bytes);
  m_saver.changed(false);
  if (current.isValid() && current.row() < m_model.rowCount() &&
      current.column() < m_model.columnCount()) {
    m_selection.setCurrentIndex(m_model.index(current.row(), current.column()),
                                QItemSelectionModel::NoUpdate);
  }
  emitFormatChanged();
  Q_EMIT readOnlyChanged();
  Q_EMIT loaded(false);
}

void CsvSession::showTable(CsvTable table) {
  m_reading = true;
  m_model.setTable(std::move(table));
  m_reading = false;
}

CsvFormat CsvSession::shownFormat() const {
  return m_newFormat.value_or(m_model.table().format());
}

void CsvSession::changeFormat(const CsvFormat &format) {
  if (format == shownFormat()) {
    return;
  }
  // The workspace opens another document, or the file did not open.
  if (!m_workspace || m_workspace->documentLoad() != m_load ||
      m_path.isEmpty() || m_tooLarge) {
    emitFormatChanged();
    return;
  }
  // NOTE-20: each save goes to the copy, which a read in the new format would
  // fill with the rows of the other version.
  if (const QString copy = m_saver.conflictCopy(); !copy.isEmpty()) {
    emitFormatChanged();
    Q_EMIT notified(
        tr("Your edits are in %1, so %2 keeps its format until it opens again")
            .arg(copy, m_path));
    return;
  }
  if (m_newFormat) {
    m_newFormat = format;
    emitFormatChanged();
    if (!m_formatSaving) {
      read(m_load, m_workspace->documentPath());
    }
    return;
  }
  // The text of the open cell goes into the file in the format that it was
  // typed in.
  leaveCell();
  m_newFormat = format;
  m_formatSaving = true;
  emitFormatChanged();
  Q_EMIT readOnlyChanged();
  m_saver.save();
  if (!m_saver.isSaving()) {
    settleFormatSave();
  }
}

void CsvSession::settleFormatSave() {
  m_formatSaving = false;
  // A conflict copy or a failed save: a read again would drop the edits.
  if (!m_workspace || !m_saver.conflictCopy().isEmpty() || hasUnsavedEdit()) {
    stopFormatChange();
    return;
  }
  read(m_load, m_workspace->documentPath());
}

void CsvSession::showNewFormat(const std::shared_ptr<CsvRead> &read,
                               CsvTable table) {
  m_newFormat.reset();
  m_readWaits = false;
  showAgain(std::move(table), *read);
  measureColumns();
  if (!read->keepError.isEmpty()) {
    Q_EMIT failed(read->keepError);
  }
}

void CsvSession::stopFormatChange() {
  m_formatSaving = false;
  if (!m_newFormat) {
    return;
  }
  m_newFormat.reset();
  emitFormatChanged();
  Q_EMIT readOnlyChanged();
}

void CsvSession::emitFormatChanged() {
  // A combo box takes its new choices before it looks for its value in them.
  Q_EMIT encodingsChanged();
  Q_EMIT formatChanged();
}

void CsvSession::leaveCell() {
  if (!putOrDropCell()) {
    readAgainIfWaiting();
  }
}

bool CsvSession::putOrDropCell() {
  if (!m_cellOpen || putAndCloseCell()) {
    return true;
  }
  const QString message = m_cellError;
  closeCell();
  Q_EMIT notified(message);
  return false;
}

void CsvSession::closeCell() {
  if (!m_cellOpen && m_typed.isEmpty() && m_cellError.isEmpty()) {
    return;
  }
  m_cellOpen = false;
  m_typed.clear();
  m_cellError.clear();
  Q_EMIT openCellChanged();
  Q_EMIT typedChanged();
  Q_EMIT cellErrorChanged();
}

void CsvSession::currentChanged(const QModelIndex &current) {
  // The grid shows what a command takes: a move of the cell leaves the lines.
  if (!m_selectingLines) {
    m_lineKind = CsvSelection::Kind::None;
    m_selection.select(current, QItemSelectionModel::ClearAndSelect);
  }
  Q_EMIT currentCellChanged();
  if (m_cellOpen &&
      (m_openRow < 0 || current != m_model.index(m_openRow, m_openColumn))) {
    leaveCell();
  }
}

bool CsvSession::hasUnsavedEdit() const {
  if (m_cellOpen && m_typed != valueOf(m_openRow, m_openColumn)) {
    return true;
  }
  const CsvTable &table = m_model.table();
  return table.isWritable() &&
         table.bytes().value_or(QByteArray()) != m_saver.file().bytes;
}

QString CsvSession::valueOf(int row, int column) const {
  if (row < 0) {
    return m_model.headerData(column, Qt::Horizontal, Qt::EditRole).toString();
  }
  return m_model.index(row, column).data(Qt::EditRole).toString();
}

void CsvSession::measureColumns() {
  const QFontMetricsF metrics(m_font);
  const int columns = m_model.columnCount();
  const int rows = std::min(m_model.rowCount(), measuredRows);
  m_columnWidths.clear();
  m_columnWidths.reserve(columns);
  for (int column = 0; column < columns; ++column) {
    qreal widest = metrics.horizontalAdvance(
        m_model.headerData(column, Qt::Horizontal).toString());
    for (int row = 0; row < rows; ++row) {
      widest =
          std::max(widest, metrics.horizontalAdvance(
                               m_model.index(row, column).data().toString()));
    }
    m_columnWidths.append(std::clamp(widest + (2 * m_cellPadding),
                                     minColumnWidth, maxColumnWidth));
  }
  Q_EMIT columnWidthsChanged();
}

bool CsvSession::readyForCommand() { return !isReadOnly() && commitCell(); }

void CsvSession::run(Command command) {
  if (readyForCommand()) {
    select((m_model.*command)(selected(), m_selection.currentIndex()));
  }
}

CsvSelection CsvSession::selected() const {
  CsvSelection selection{.kind = m_lineKind, .items = {}};
  if (m_lineKind == CsvSelection::Kind::Rows) {
    const QModelIndexList rows = m_selection.selectedRows();
    selection.items.reserve(rows.size());
    for (const QModelIndex &row : rows) {
      selection.items.append(row.row());
    }
  } else if (m_lineKind == CsvSelection::Kind::Columns) {
    const QModelIndexList columns = m_selection.selectedColumns();
    selection.items.reserve(columns.size());
    for (const QModelIndex &column : columns) {
      selection.items.append(column.column());
    }
  }
  std::ranges::sort(selection.items);
  if (selection.items.isEmpty()) {
    selection.kind = CsvSelection::Kind::None;
  }
  return selection;
}

void CsvSession::select(const CsvSelection &selection) {
  const bool rows = selection.kind == CsvSelection::Kind::Rows;
  if (selection.kind == CsvSelection::Kind::None || selection.items.isEmpty() ||
      m_model.rowCount() == 0 || m_model.columnCount() == 0) {
    return;
  }
  QList<int> items = selection.items;
  std::ranges::sort(items);
  const auto [repeated, end] = std::ranges::unique(items);
  items.erase(repeated, end);
  // One range for each run: the selection model checks each range for each
  // row that it gives.
  QItemSelection lines;
  const QList<CsvRange> runs = CsvTableModel::runsOf(items);
  for (const CsvRange &run : runs) {
    const auto first = static_cast<int>(run.first);
    const auto last = static_cast<int>(run.first + run.count - 1);
    if (rows) {
      lines.select(m_model.index(first, 0),
                   m_model.index(last, m_model.columnCount() - 1));
    } else {
      lines.select(m_model.index(0, first),
                   m_model.index(m_model.rowCount() - 1, last));
    }
  }
  const QModelIndex current = m_selection.currentIndex();
  const int first = selection.items.first();
  m_selectingLines = true;
  m_selection.setCurrentIndex(
      rows ? m_model.index(first, std::max(current.column(), 0))
           : m_model.index(std::max(current.row(), 0), first),
      QItemSelectionModel::NoUpdate);
  m_selection.select(lines, QItemSelectionModel::ClearAndSelect);
  m_selectingLines = false;
  m_lineKind = selection.kind;
  m_anchor = first;
}

QString CsvSession::refusalOf(const CsvRefusal &refusal) const {
  if (!refusal.cell) {
    return refusal.message;
  }
  const QString column =
      CsvTableModel::letters(static_cast<int>(refusal.cell->column));
  const qsizetype titles =
      m_model.table().format().header == CsvHeader::On ? 1 : 0;
  if (refusal.cell->record < titles) {
    return tr("Title of column %1: %2").arg(column, refusal.message);
  }
  return tr("Cell %1%2: %3")
      .arg(column)
      .arg(refusal.cell->record - titles + 1)
      .arg(refusal.message);
}
