#pragma once

#include "appconfiguration.h"
#include "markdowndocument.h"
#include "notemetadata.h"
#include "richtextwriter.h"
#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// D3: the open note of a workspace in view mode, with one row for each block
// that the view draws. A row inside a list or a quote has the depths of both. A
// text row gives its content as rich text, in which each link is an `a` tag.
class NoteDocumentModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)
  Q_PROPERTY(QColor linkColor READ linkColor WRITE setLinkColor NOTIFY
                 colorsChanged FINAL)
  // LINK-11
  Q_PROPERTY(QColor invalidLinkColor READ invalidLinkColor WRITE
                 setInvalidLinkColor NOTIFY colorsChanged FINAL)
  // The background of highlighted text.
  Q_PROPERTY(QColor markColor READ markColor WRITE setMarkColor NOTIFY
                 colorsChanged FINAL)
  // The background of inline code and of formulas.
  Q_PROPERTY(QColor codeColor READ codeColor WRITE setCodeColor NOTIFY
                 colorsChanged FINAL)
  // The text and the background of a hidden spoiler.
  Q_PROPERTY(QColor spoilerColor READ spoilerColor WRITE setSpoilerColor NOTIFY
                 colorsChanged FINAL)
  Q_PROPERTY(QFont codeFont READ codeFont CONSTANT FINAL)

public:
  enum class Kind {
    Heading,
    Text,
    Code,
    Math,
    Table,
    Image,
    Rule,
    Contents,
    Footnote,
  };
  Q_ENUM(Kind)
  enum class Task { None, Open, Done };
  Q_ENUM(Task)
  enum Role {
    KindRole = Qt::UserRole + 1,
    // Heading, Text, Footnote and Contents: rich text. Code and Math: the
    // source as rich text.
    TextRole,
    // The 0-based first line of the source of the block.
    LineRole,
    // Heading: 1 to 6.
    LevelRole,
    ListDepthRole,
    QuoteDepthRole,
    // The first row of a list item: a bullet or a number. A footnote: its
    // number.
    MarkerRole,
    // The first row of a list item.
    TaskRole,
    // Code and Math: the source as plain text.
    CodeRole,
    // Table: the rich text of each cell, row by row, with the header row
    // first.
    CellsRole,
    ColumnsRole,
    // Table: the Qt::Alignment of each column.
    AlignmentsRole,
    // Image: the URL that loads it, or an empty URL when it cannot load.
    SourceRole,
    // Image: its alt text, or else its source.
    AltRole,
    // Image: the width of its img tag, or 0 for its natural width.
    ImageWidthRole,
  };

  explicit NoteDocumentModel(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);
  [[nodiscard]] QColor linkColor() const;
  void setLinkColor(const QColor &color);
  [[nodiscard]] QColor invalidLinkColor() const;
  void setInvalidLinkColor(const QColor &color);
  [[nodiscard]] QColor markColor() const;
  void setMarkColor(const QColor &color);
  [[nodiscard]] QColor codeColor() const;
  void setCodeColor(const QColor &color);
  [[nodiscard]] QColor spoilerColor() const;
  void setSpoilerColor(const QColor &color);
  [[nodiscard]] static QFont codeFont();

  // The row of the block at `line`, or else of the last block before it.
  Q_INVOKABLE [[nodiscard]] int rowForLine(int line) const;
  // The first source line of `row`, or -1.
  Q_INVOKABLE [[nodiscard]] int lineAt(int row) const;

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void configurationChanged();
  void colorsChanged();
  // The rows are new, after the view took the reset. `sameNote` is false
  // for another note than the one before.
  void rowsRebuilt(bool sameNote);

private:
  struct Row {
    Kind kind = Kind::Text;
    int line = 0;
    int level = 0;
    int listDepth = 0;
    int quoteDepth = 0;
    QString marker;
    Task task = Task::None;
    // The line of the task mark of a list item.
    int taskLine = -1;
    // The inline content: one for a heading and a text, one for each
    // paragraph of a footnote, one for each cell of a table.
    QList<QList<InlineNode>> texts;
    int columns = 0;
    QList<int> alignments;
    // Code and Math.
    QString code;
    // Image.
    QString imageSource;
    QString alt;
    int imageWidth = 0;
    // The number of the first spoiler of the row in the note.
    int firstSpoiler = 0;
    // What the view shows.
    QString html;
    QStringList cells;
  };
  class RowBuilder;

  void rebuild();
  void setColor(QColor RichTextColors::*color, const QColor &value);
  // Renders the rows again, once, after the current event.
  void scheduleRender();
  void renderAll();
  void render(Row &row) const;
  [[nodiscard]] QString contentsHtml() const;

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  RichTextContext m_context;
  QList<NoteHeading> m_headings;
  QList<Row> m_rows;
  bool m_renderScheduled = false;
};
