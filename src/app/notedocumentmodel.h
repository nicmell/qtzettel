#pragma once

#include "appconfiguration.h"
#include "frontmatter.h"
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

#include <vector>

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
  // False while the view of the rows is hidden: a change of the note then
  // rebuilds the rows when the view shows again.
  Q_PROPERTY(bool shown READ shown WRITE setShown NOTIFY shownChanged FINAL)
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
  // The background of the matches of the search in the note, and of the
  // match that it shows.
  Q_PROPERTY(QColor matchColor READ matchColor WRITE setMatchColor NOTIFY
                 colorsChanged FINAL)
  Q_PROPERTY(QColor currentMatchColor READ currentMatchColor WRITE
                 setCurrentMatchColor NOTIFY colorsChanged FINAL)
  Q_PROPERTY(QFont codeFont READ codeFont CONSTANT FINAL)
  // VIEW-07: the text that the search in the note looks for, in any letter
  // case. Empty for no search.
  Q_PROPERTY(
      QString findText READ findText WRITE setFindText NOTIFY findChanged FINAL)
  Q_PROPERTY(int matchCount READ matchCount NOTIFY findChanged FINAL)
  // The match that the search shows, from 0, or -1.
  Q_PROPERTY(int currentMatch READ currentMatch NOTIFY findChanged FINAL)
  // The row of the current match, or -1.
  Q_PROPERTY(int currentMatchRow READ currentMatchRow NOTIFY findChanged FINAL)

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
  [[nodiscard]] bool shown() const;
  void setShown(bool shown);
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
  [[nodiscard]] QColor matchColor() const;
  void setMatchColor(const QColor &color);
  [[nodiscard]] QColor currentMatchColor() const;
  void setCurrentMatchColor(const QColor &color);
  [[nodiscard]] static QFont codeFont();
  [[nodiscard]] QString findText() const;
  void setFindText(const QString &text);
  [[nodiscard]] int matchCount() const;
  [[nodiscard]] int currentMatch() const;
  [[nodiscard]] int currentMatchRow() const;

  // The next match of the search, after the last one the first one.
  Q_INVOKABLE void findNext();
  Q_INVOKABLE void findPrevious();
  // VIEW-02: ticks or unticks the task of `row`, and saves the note.
  Q_INVOKABLE void toggleTask(int row);
  // Shows the text of the spoiler `spoiler` of the note.
  Q_INVOKABLE void showSpoiler(int spoiler);
  Q_INVOKABLE void copySpoiler(int spoiler) const;
  // VIEW-03: copies the source of the code block of `row`.
  Q_INVOKABLE void copyCode(int row) const;
  // LINK-07: the row of the heading that `reference` names by its text or by
  // its slug, or -1.
  Q_INVOKABLE [[nodiscard]] int rowForHeading(const QString &reference) const;
  Q_INVOKABLE [[nodiscard]] int rowForFootnote(int number) const;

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
  void shownChanged();
  void colorsChanged();
  // The rows are new, after the view took the reset. `sameNote` is false
  // after an open or a close, and true after a read again or a move of the
  // open note.
  void rowsRebuilt(bool sameNote);
  void findChanged();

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
    // Footnote: its number.
    int footnote = 0;
    // The number of the first spoiler of the row in the note, and the count
    // of its spoilers.
    int firstSpoiler = 0;
    int spoilers = 0;
    // The number of the first match of the search in the row, and the count
    // of its matches.
    int firstMatch = 0;
    int matches = 0;
    // What the view shows.
    QString html;
    QStringList cells;
  };
  class RowBuilder;

  // The numbers of the first spoiler and of the first match of a text.
  struct TextStart {
    int spoiler = 0;
    int match = 0;
  };

  // The rich text of one text of a row.
  struct RenderedText {
    QString html;
    int nextSpoiler = 0;
    int matches = 0;
  };

  void rebuild();
  // Takes the facts of `note` that its rich text needs.
  void takeNote(const NoteContent &note, const Frontmatter &frontmatter);
  void setColor(QColor RichTextColors::*color, const QColor &value);
  // Renders the rows again, once, after the current event.
  void scheduleRender();
  void renderAll();
  // Renders each row, and counts the matches of the search.
  void renderRows();
  void renderRow(int row);
  void render(Row &row) const;
  [[nodiscard]] RenderedText renderText(const QList<InlineNode> &nodes,
                                        TextStart start) const;
  // After a change of the matches: the first match when the current one is
  // not a match, and -1 with no match. Renders the row of a new current match
  // and emits nothing.
  void settleCurrentMatch();
  void moveCurrentMatch(int offset);
  [[nodiscard]] const Row &rowAt(int row) const;
  // The row of the spoiler or the match `number`, with the first number of a
  // row and its count in the members `first` and `count`.
  [[nodiscard]] int rowOf(int number, int Row::*first, int Row::*count) const;
  [[nodiscard]] QString contentsHtml() const;

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  // The Workspace::documentLoad() of the rows.
  int m_documentLoad = -1;
  bool m_shown = true;
  // True when the rows wait for the view to show.
  bool m_stale = false;
  RichTextContext m_context;
  QList<NoteHeading> m_headings;
  std::vector<Row> m_rows;
  QString m_findText;
  int m_matchCount = 0;
  int m_currentMatch = -1;
  bool m_renderScheduled = false;
};
