#pragma once

#include <QColor>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QString>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

struct TextRange;

// EDIT-06, EDIT-08, EDIT-09 and EDIT-10: the colors of the Markdown source in
// edit mode, block by block.
class MarkdownHighlighter : public QSyntaxHighlighter {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE
                 setTextDocument NOTIFY textDocumentChanged FINAL)
  // With coloring off, the highlighter sets no format.
  Q_PROPERTY(bool coloring READ coloring WRITE setColoring NOTIFY
                 coloringChanged FINAL)
  // Of links, tags and authors.
  Q_PROPERTY(QColor linkColor READ linkColor WRITE setLinkColor NOTIFY
                 colorsChanged FINAL)
  Q_PROPERTY(QColor strongColor READ strongColor WRITE setStrongColor NOTIFY
                 colorsChanged FINAL)
  Q_PROPERTY(QColor emphasisColor READ emphasisColor WRITE setEmphasisColor
                 NOTIFY colorsChanged FINAL)
  // The background of code.
  Q_PROPERTY(QColor codeColor READ codeColor WRITE setCodeColor NOTIFY
                 colorsChanged FINAL)
  // Of comments and of the frontmatter.
  Q_PROPERTY(QColor secondaryColor READ secondaryColor WRITE setSecondaryColor
                 NOTIFY colorsChanged FINAL)
  // The underline of the error line of the frontmatter.
  Q_PROPERTY(QColor errorColor READ errorColor WRITE setErrorColor NOTIFY
                 colorsChanged FINAL)
  // The background of the spaces of a line break.
  Q_PROPERTY(QColor markColor READ markColor WRITE setMarkColor NOTIFY
                 colorsChanged FINAL)

public:
  explicit MarkdownHighlighter(QObject *parent = nullptr);

  [[nodiscard]] QQuickTextDocument *textDocument() const;
  void setTextDocument(QQuickTextDocument *document);
  [[nodiscard]] bool coloring() const;
  void setColoring(bool colors);
  [[nodiscard]] QColor linkColor() const;
  void setLinkColor(const QColor &color);
  [[nodiscard]] QColor strongColor() const;
  void setStrongColor(const QColor &color);
  [[nodiscard]] QColor emphasisColor() const;
  void setEmphasisColor(const QColor &color);
  [[nodiscard]] QColor codeColor() const;
  void setCodeColor(const QColor &color);
  [[nodiscard]] QColor secondaryColor() const;
  void setSecondaryColor(const QColor &color);
  [[nodiscard]] QColor errorColor() const;
  void setErrorColor(const QColor &color);
  [[nodiscard]] QColor markColor() const;
  void setMarkColor(const QColor &color);

Q_SIGNALS:
  void textDocumentChanged();
  void coloringChanged();
  void colorsChanged();

protected:
  void highlightBlock(const QString &text) override;

private:
  // FM-01: the lines of the frontmatter block, and the line of its error.
  struct FrontmatterLines {
    int count = 0;
    std::optional<int> errorLine;

    friend bool operator==(const FrontmatterLines &,
                           const FrontmatterLines &) = default;
  };

  void setColor(QColor &member, const QColor &color);
  // One rehighlight after the changes of this turn of the event loop.
  void requestRehighlight();
  void watch(QTextDocument *document);
  void takeChange(TextRange changed);
  // Finds the block again. Rehighlights the lines that it adds or drops.
  void findFrontmatter();
  // A line outside the frontmatter and outside code, after a line that ends
  // in the state `previous`.
  void highlightLine(const QString &text, int previous);
  // The line that highlightInline() colors.
  struct InlineLine;

  void highlightInline(const QString &text, qsizetype from);
  void applyPattern(InlineLine &line, const QRegularExpression &pattern,
                    const QTextCharFormat &format, bool takes);
  void highlightComments(InlineLine &line);
  void highlightBreak(const QString &text);
  // Merges `format` into the formats of [start, start + count).
  void addFormat(qsizetype start, qsizetype count,
                 const QTextCharFormat &format);
  [[nodiscard]] QTextCharFormat headingFormat(int level) const;
  [[nodiscard]] QTextCharFormat codeFormat() const;
  [[nodiscard]] static QTextCharFormat colored(const QColor &color);

  QPointer<QQuickTextDocument> m_textDocument;
  QPointer<QTextDocument> m_watched;
  QMetaObject::Connection m_watching;
  bool m_rehighlightPending = false;
  bool m_coloring = true;
  QColor m_linkColor;
  QColor m_strongColor;
  QColor m_emphasisColor;
  QColor m_codeColor;
  QColor m_secondaryColor;
  QColor m_errorColor;
  QColor m_markColor;
  FrontmatterLines m_frontmatter;
};
