#include "csvsession.h"

#include "csvdetector.h"
#include "csvdocumentformat.h"
#include "csvformat.h"
#include "fileoperations.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QLocale>
#include <QVariant>

#include <algorithm>
#include <expected>
#include <utility>

namespace {

using ReadResult = std::optional<std::shared_ptr<CsvRead>>;

QString csvFormatId() { return CsvDocumentFormat().id(); }

// The file at `path`, which is `localFile` on the disk, read in `format`,
// or with the format of the detection. None when the repository is no
// longer open: the workspace closed the document.
std::expected<ReadResult, QString>
readOn(DocumentWork &work, const QString &path, const QFileInfo &localFile,
       const std::optional<CsvFormat> &format) {
  if (work.index == nullptr || work.state == nullptr) {
    return std::nullopt;
  }
  auto read = std::make_shared<CsvRead>();
  read->size = localFile.size();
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
  read->table.emplace(read->bytes,
                      format ? *format : detectCsvFormat(read->bytes));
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
  m_saver.setEndInput([this] { leaveCell(); });
  connect(&m_saver, &DocumentSaver::stateChanged, this,
          &CsvSession::statusChanged);
  connect(&m_saver, &DocumentSaver::failed, this, &CsvSession::failed);
  connect(&m_saver, &DocumentSaver::notified, this, &CsvSession::notified);
  // A save that went to a conflict copy, or failed, leaves the read before
  // it as the last one.
  connect(&m_saver, &DocumentSaver::settled, this, [this](bool wrote) {
    if (!wrote && m_lastRead) {
      follow(m_lastRead);
    }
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
  return static_cast<int>(m_model.table().format().encoding);
}

int CsvSession::separator() const {
  return static_cast<int>(m_model.table().format().separator);
}

int CsvSession::quotes() const {
  return static_cast<int>(m_model.table().format().quotes);
}

int CsvSession::decimal() const {
  return static_cast<int>(m_model.table().format().decimal);
}

int CsvSession::header() const {
  return static_cast<int>(m_model.table().format().header);
}

bool CsvSession::isReadOnly() const {
  return m_path.isEmpty() || m_tooLarge || !m_model.table().isWritable();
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
  if (!m_cellOpen) {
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
  closeCell();
  return true;
}

void CsvSession::dropCell() { closeCell(); }

void CsvSession::setCurrent(int row, int column) {
  const QModelIndex index = m_model.index(row, column);
  if (index.isValid()) {
    m_selection.setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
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
  const int read = ++m_read;
  const QUuid repository = QUuid::fromString(m_workspace->repositoryId());
  // A read again keeps the format of the table.
  const std::optional<CsvFormat> format =
      load == m_load && !m_tooLarge && !m_path.isEmpty()
          ? std::optional(m_model.table().format())
          : std::nullopt;
  m_workspace
      ->work<ReadResult>(
          repository,
          [path, format,
           localFile = QFileInfo(m_workspace->fileUrl(path).toLocalFile())](
              DocumentWork &work) {
            return readOn(work, path, localFile, format);
          })
      .then(this, [this, read, load, repository,
                   path](const std::expected<ReadResult, QString> &result) {
        if (read != m_read) {
          return;
        }
        if (!result) {
          Q_EMIT failed(result.error());
          // The grid keeps the table that it shows.
          if (load != m_load && m_workspace) {
            m_workspace->cancelOpen(load);
          }
          return;
        }
        if (!*result) {
          return;
        }
        if (load != m_load || (**result)->tooLarge || m_tooLarge) {
          take(load, repository, path, **result);
          return;
        }
        m_path = path;
        follow(**result);
      });
}

void CsvSession::take(int load, QUuid repository, const QString &path,
                      const std::shared_ptr<CsvRead> &read) {
  // The saver put the text of the open cell into the table that it saved.
  closeCell();
  m_load = load;
  m_repository = repository;
  m_path = path;
  m_tooLarge = read->tooLarge;
  m_size = read->size;
  m_lastRead = read;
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
  Q_EMIT formatChanged();
  Q_EMIT readOnlyChanged();
  Q_EMIT statusChanged();
  Q_EMIT loaded(true);
}

void CsvSession::follow(const std::shared_ptr<CsvRead> &read) {
  m_lastRead = read;
  if (m_saver.file().path.isEmpty() || m_saver.isSaving()) {
    return;
  }
  if (read->bytes == m_saver.file().bytes) {
    m_saver.takeRead(read->stamp, read->bytes);
    return;
  }
  // NOTE-19: the next save makes a conflict copy.
  if (hasUnsavedEdit() || !read->table) {
    return;
  }
  const QModelIndex current = m_selection.currentIndex();
  closeCell();
  showTable(*std::move(read->table));
  read->table.reset();
  m_saver.takeRead(read->stamp, read->bytes);
  m_saver.changed(false);
  if (current.isValid() && current.row() < m_model.rowCount() &&
      current.column() < m_model.columnCount()) {
    m_selection.setCurrentIndex(m_model.index(current.row(), current.column()),
                                QItemSelectionModel::NoUpdate);
  }
  Q_EMIT formatChanged();
  Q_EMIT readOnlyChanged();
  Q_EMIT loaded(false);
}

void CsvSession::showTable(CsvTable table) {
  m_reading = true;
  m_model.setTable(std::move(table));
  m_reading = false;
}

void CsvSession::leaveCell() {
  if (!m_cellOpen || commitCell()) {
    return;
  }
  const QString message = m_cellError;
  closeCell();
  Q_EMIT notified(message);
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
