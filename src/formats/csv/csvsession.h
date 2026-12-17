#pragma once

#include "appconfiguration.h"
#include "csvtable.h"
#include "csvtablemodel.h"
#include "documentsaver.h"
#include "filestore.h"
#include "workspace.h"

#include <QByteArray>
#include <QFont>
#include <QItemSelectionModel>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QUuid>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>
#include <memory>
#include <optional>

// A read of the open CSV file on the worker thread.
struct CsvRead {
  FileStamp stamp;
  QByteArray bytes;
  // The size of the file, also when it is too large to read.
  qint64 size = 0;
  bool tooLarge = false;
  // None for a file that is too large, and for the bytes of the last save.
  std::optional<CsvTable> table;
  // Why the read in the format that the user chose did not keep it for the
  // next open, or an empty text.
  QString keepError;
};

// The open CSV file of a workspace, as the grid shows it: its read, its save,
// its format, its model and the open cell. After each documentChanged it reads
// the file with Workspace::work(). Its messages go to failed() and notified().
//
// A change of the format saves the edits in the format before it, then reads
// the file again in the new one. The document state of LocalState keeps the
// format that the user chose for the next open of the file.
class CsvSession : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)
  Q_PROPERTY(CsvTableModel *model READ model CONSTANT FINAL)
  // The current cell and the selected rows or columns of the grid.
  Q_PROPERTY(QItemSelectionModel *selection READ selection CONSTANT FINAL)
  // The five parts of the format, as the values of the enums of csvformat.h:
  // the format of the table, or the one that the file loads again in.
  Q_PROPERTY(
      int encoding READ encoding WRITE setEncoding NOTIFY formatChanged FINAL)
  Q_PROPERTY(int separator READ separator WRITE setSeparator NOTIFY
                 formatChanged FINAL)
  Q_PROPERTY(int quotes READ quotes WRITE setQuotes NOTIFY formatChanged FINAL)
  Q_PROPERTY(
      int decimal READ decimal WRITE setDecimal NOTIFY formatChanged FINAL)
  Q_PROPERTY(
      bool header READ hasHeader WRITE setHeader NOTIFY formatChanged FINAL)
  // From a change of the format to the end of the read in it.
  Q_PROPERTY(
      bool changingFormat READ isChangingFormat NOTIFY readOnlyChanged FINAL)
  // The choices of each part of the format, as objects with a text and the
  // value of the part. UTF-16 and UTF-32 take the byte order of the file, and
  // only the encoding of the file names its order.
  Q_PROPERTY(
      QVariantList encodings READ encodings NOTIFY encodingsChanged FINAL)
  Q_PROPERTY(QVariantList separators READ separators CONSTANT FINAL)
  Q_PROPERTY(QVariantList quoteStyles READ quoteStyles CONSTANT FINAL)
  Q_PROPERTY(QVariantList decimalSigns READ decimalSigns CONSTANT FINAL)
  // The format in short, such as "; · UTF-8 · Header".
  Q_PROPERTY(
      QString formatSummary READ formatSummary NOTIFY formatChanged FINAL)
  // The five parts of the format, for the information of the file.
  Q_PROPERTY(QString formatText READ formatText NOTIFY formatChanged FINAL)
  // The format that "Convert…" starts with: UTF-8, `,`, `""`, `.` and the
  // header of the file, with the keys of convert().
  Q_PROPERTY(QVariantMap convertedFormat READ convertedFormat NOTIFY
                 formatChanged FINAL)
  // The name that "Convert…" proposes: `<name>-converted.csv`.
  Q_PROPERTY(QString convertedName READ convertedName NOTIFY pathChanged FINAL)
  // The grid has a current cell.
  Q_PROPERTY(bool hasCurrent READ hasCurrent NOTIFY currentCellChanged FINAL)
  // The columns and the rows, such as "5 columns, 214 rows".
  Q_PROPERTY(QString counts READ counts NOTIFY countsChanged FINAL)
  // No edit is possible: during the read of another file, during a change of
  // the format, for a file that is too large, and for a table that
  // CsvTable::isWritable() refuses.
  Q_PROPERTY(bool readOnly READ isReadOnly NOTIFY readOnlyChanged FINAL)
  // Why the table is read-only, or an empty text.
  Q_PROPERTY(QString error READ error NOTIFY readOnlyChanged FINAL)
  // The state of the save, for the bar of the document.
  Q_PROPERTY(QString status READ status NOTIFY statusChanged FINAL)
  // A file over the limit does not open. The message gives its size.
  Q_PROPERTY(bool tooLarge READ isTooLarge NOTIFY readOnlyChanged FINAL)
  Q_PROPERTY(
      QString tooLargeMessage READ tooLargeMessage NOTIFY readOnlyChanged FINAL)
  // The text of the open cell. The editor writes each change of its text.
  Q_PROPERTY(QString typed READ typed WRITE setTyped NOTIFY typedChanged FINAL)
  Q_PROPERTY(bool cellOpen READ isCellOpen NOTIFY openCellChanged FINAL)
  // The open cell: a row of the model, or -1 for the title of a column.
  Q_PROPERTY(int openRow READ openRow NOTIFY openCellChanged FINAL)
  Q_PROPERTY(int openColumn READ openColumn NOTIFY openCellChanged FINAL)
  // Why the table refused the text of the open cell, or an empty text.
  Q_PROPERTY(QString cellError READ cellError NOTIFY cellErrorChanged FINAL)
  Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged FINAL)
  Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged FINAL)
  // The font of the cells, and the space at each side of a value, for
  // columnWidths.
  Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged FINAL)
  Q_PROPERTY(qreal cellPadding READ cellPadding WRITE setCellPadding NOTIFY
                 fontChanged FINAL)
  // The width of each column at the open of the file: the widest value of its
  // first rows, with its padding, from minColumnWidth to maxColumnWidth.
  Q_PROPERTY(QList<double> columnWidths READ columnWidths NOTIFY
                 columnWidthsChanged FINAL)

public:
  // A larger file does not open.
  static constexpr qint64 maxBytes = qint64{50} * 1024 * 1024;
  static constexpr int measuredRows = 200;
  static constexpr qreal minColumnWidth = 60;
  static constexpr qreal maxColumnWidth = 320;

  explicit CsvSession(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);
  [[nodiscard]] CsvTableModel *model();
  [[nodiscard]] QItemSelectionModel *selection();
  // The path of the file of the last read that the session took.
  [[nodiscard]] QString path() const;
  [[nodiscard]] int encoding() const;
  void setEncoding(int encoding);
  [[nodiscard]] int separator() const;
  void setSeparator(int separator);
  [[nodiscard]] int quotes() const;
  void setQuotes(int quotes);
  [[nodiscard]] int decimal() const;
  void setDecimal(int decimal);
  [[nodiscard]] bool hasHeader() const;
  void setHeader(bool header);
  [[nodiscard]] bool isChangingFormat() const;
  [[nodiscard]] QVariantList encodings() const;
  [[nodiscard]] static QVariantList separators();
  [[nodiscard]] static QVariantList quoteStyles();
  [[nodiscard]] static QVariantList decimalSigns();
  [[nodiscard]] QString formatSummary() const;
  [[nodiscard]] QString counts() const;
  [[nodiscard]] QString formatText() const;
  [[nodiscard]] QString convertedName() const;
  [[nodiscard]] QVariantMap convertedFormat() const;
  [[nodiscard]] bool hasCurrent() const;
  [[nodiscard]] bool isReadOnly() const;
  [[nodiscard]] QString error() const;
  [[nodiscard]] QString status() const;
  [[nodiscard]] bool isTooLarge() const;
  [[nodiscard]] QString tooLargeMessage() const;
  [[nodiscard]] QString typed() const;
  void setTyped(const QString &typed);
  [[nodiscard]] bool isCellOpen() const;
  [[nodiscard]] int openRow() const;
  [[nodiscard]] int openColumn() const;
  [[nodiscard]] QString cellError() const;
  [[nodiscard]] bool canUndo() const;
  [[nodiscard]] bool canRedo() const;
  [[nodiscard]] QFont font() const;
  void setFont(const QFont &font);
  [[nodiscard]] qreal cellPadding() const;
  void setCellPadding(qreal padding);
  [[nodiscard]] QList<double> columnWidths() const;

  // Opens a cell with its value in `typed`, after the text of the cell that
  // was open goes into the table. A cell of the model becomes the current
  // cell.
  Q_INVOKABLE void openCell(int row, int column);
  // Puts `typed` into the table, and closes the cell. If the table refuses the
  // text, the cell stays open, cellError says why, and the answer is false.
  Q_INVOKABLE bool commitCell();
  // Closes the cell, and drops its text.
  Q_INVOKABLE void dropCell();
  // Makes the cell current, and the only one selected.
  Q_INVOKABLE void setCurrent(int row, int column);
  // Moves the current cell by `rows` and `columns`, inside the table.
  Q_INVOKABLE void moveCurrent(int rows, int columns);
  // GRID-05: selects the row or the column `index`. Shift selects the range
  // from the last one, and Control adds it or takes it away.
  Q_INVOKABLE void selectLine(Qt::Orientation orientation, int index,
                              Qt::KeyboardModifiers modifiers);
  // The row `row` with a column of -1, the column `column` with a row of -1,
  // else the cell, for its menu. A selection that holds it stays.
  Q_INVOKABLE void selectForMenu(int row, int column);
  // Enter or F2: opens the title of the selected column with "Header" on,
  // else the current cell.
  Q_INVOKABLE void openCurrent();

  // The commands of the section "Editing and writing" of the contract. Each
  // one first puts the text of the open cell into the table, and does nothing
  // if the table refuses it. It works on the selected rows or columns, else on
  // the current cell, and selects what the command gives.
  Q_INVOKABLE void addRowAbove();
  Q_INVOKABLE void addRowBelow();
  Q_INVOKABLE void deleteRows();
  Q_INVOKABLE void moveRowsUp();
  Q_INVOKABLE void moveRowsDown();
  Q_INVOKABLE void addColumnLeft();
  Q_INVOKABLE void addColumnRight();
  Q_INVOKABLE void deleteColumns();
  Q_INVOKABLE void moveColumnsLeft();
  Q_INVOKABLE void moveColumnsRight();
  Q_INVOKABLE void clear();
  Q_INVOKABLE void copy();
  Q_INVOKABLE void cut();
  Q_INVOKABLE void paste();
  Q_INVOKABLE void undo();
  Q_INVOKABLE void redo();
  Q_INVOKABLE void selectAll();
  // Opens the title of the column of the current cell.
  Q_INVOKABLE void renameColumn();
  // "Convert…": writes a copy of the table in `format`, with the keys of
  // convertedFormat, as `fileName` in the folder of the file. Then
  // converted() or convertFailed().
  Q_INVOKABLE void convert(const QVariantMap &format, const QString &fileName);

  // Puts `typed` into the table, and saves now.
  Q_INVOKABLE void save();
  Q_INVOKABLE void showInFolder();

Q_SIGNALS:
  void workspaceChanged();
  void configurationChanged();
  void formatChanged();
  void encodingsChanged();
  void countsChanged();
  void readOnlyChanged();
  void statusChanged();
  void typedChanged();
  void openCellChanged();
  void cellErrorChanged();
  void historyChanged();
  void fontChanged();
  void columnWidthsChanged();
  void pathChanged();
  void currentCellChanged();
  // "Convert…" wrote the copy at `path`.
  void converted(const QString &path);
  void convertFailed(const QString &message);
  // The session took a read of the file: of another file, when `opened`.
  void loaded(bool opened);
  void failed(const QString &message);
  void notified(const QString &message);

private:
  // A read on its way.
  struct ReadRequest {
    int number = 0;
    int load = 0;
    QUuid repository;
    QString path;
    // The read is in m_newFormat.
    bool newFormat = false;
  };

  void documentChanged();
  void read(int load, const QString &path);
  void answer(const ReadRequest &request,
              const std::expected<std::optional<std::shared_ptr<CsvRead>>,
                                  QString> &result);
  // A read of another document.
  void take(int load, QUuid repository, const QString &path,
            const std::shared_ptr<CsvRead> &read);
  // A read of the document that the session shows.
  void follow(const std::shared_ptr<CsvRead> &read);
  // Shows `table`, the table of `read`, a read of the document that the
  // session shows, and keeps the current cell.
  void showAgain(CsvTable table, const CsvRead &read);
  void readAgainIfWaiting();
  void showTable(CsvTable table);
  [[nodiscard]] CsvFormat shownFormat() const;
  void changeFormat(const CsvFormat &format);
  // The saves before a change of the format came back.
  void settleFormatSave();
  // Shows `table`, the table of `read` in the format that the user chose.
  void showNewFormat(const std::shared_ptr<CsvRead> &read, CsvTable table);
  void stopFormatChange();
  void emitFormatChanged();
  // Puts `typed` into the table, and keeps the cell open. False, with
  // cellError, if the table refuses the text.
  [[nodiscard]] bool putCell();
  // Puts `typed` into the table, or drops it with a message, and closes the
  // cell.
  void leaveCell();
  // commitCell() with no read again.
  [[nodiscard]] bool putAndCloseCell();
  // leaveCell() with no read again. False if the table refused the text.
  bool putOrDropCell();
  void closeCell();
  void currentChanged(const QModelIndex &current);
  [[nodiscard]] bool hasUnsavedEdit() const;
  [[nodiscard]] QString valueOf(int row, int column) const;
  void measureColumns();
  using Command = CsvSelection (CsvTableModel::*)(const CsvSelection &,
                                                  const QModelIndex &);
  // Runs `command` of the model on the selection, and selects what it gives.
  void run(Command command);
  // Puts the text of the open cell into the table, and closes the cell. False
  // when the table cannot take an edit or refuses the text.
  [[nodiscard]] bool readyForCommand();
  [[nodiscard]] CsvSelection selected() const;
  void select(const CsvSelection &selection);
  // Makes `index` current, and keeps the selected lines.
  void keepLinesAt(const QModelIndex &index);
  // The message of "Convert…" for `refusal`, with the cell that it names.
  [[nodiscard]] QString refusalOf(const CsvRefusal &refusal) const;

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  CsvTableModel m_model;
  QItemSelectionModel m_selection{&m_model};
  DocumentSaver m_saver;
  int m_load = -1;
  QString m_path;
  // The model takes a read, which is no edit.
  bool m_reading = false;
  bool m_tooLarge = false;
  // From the documentChanged of another file to the end of its read.
  bool m_opening = false;
  qint64 m_size = 0;
  // The last read on its way. The answer of an older one changes nothing.
  int m_read = 0;
  // The format that the user chose, until the read in it shows.
  std::optional<CsvFormat> m_newFormat;
  // A change of the format waits for the saves of the edits before it.
  bool m_formatSaving = false;
  // A read of the document came during a save or an unsaved edit. The
  // session reads the file again when the save settles or the edit goes.
  bool m_readWaits = false;
  bool m_cellOpen = false;
  int m_openRow = 0;
  int m_openColumn = 0;
  // The row or the column of the last plain selectLine().
  int m_anchor = 0;
  // Whole rows or whole columns are selected, else cells. The selection
  // model cannot tell: a cell of a table with one row is a whole column.
  CsvSelection::Kind m_lineKind = CsvSelection::Kind::None;
  // select() and selectLine() change the current cell.
  bool m_selectingLines = false;
  QString m_typed;
  QString m_cellError;
  // The last refusal of the model.
  QString m_refusal;
  QFont m_font;
  qreal m_cellPadding = 0;
  QList<double> m_columnWidths;
};
