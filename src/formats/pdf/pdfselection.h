#pragma once

#include "pdffile.h"

#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

struct PdfSelectionAnswer;
struct PdfSelectionQueue;

// PDF-05: the selected text of one page of a PdfFile. The engine finds it, and
// the newest request replaces one that waits in its queue.
class PdfSelection : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(
      PdfFile *file READ file WRITE setFile NOTIFY fileChanged REQUIRED FINAL)
  // From 0, or -1 with no selection.
  Q_PROPERTY(int page READ page NOTIFY changed FINAL)
  // The rectangles of the lines of the selection, in points of its page.
  Q_PROPERTY(QList<QRectF> bounds READ bounds NOTIFY changed FINAL)
  Q_PROPERTY(QString text READ text NOTIFY changed FINAL)

public:
  explicit PdfSelection(QObject *parent = nullptr);
  ~PdfSelection() override;
  Q_DISABLE_COPY_MOVE(PdfSelection)

  [[nodiscard]] PdfFile *file() const;
  void setFile(PdfFile *file);
  [[nodiscard]] int page() const;
  [[nodiscard]] QList<QRectF> bounds() const;
  [[nodiscard]] QString text() const;

  // The text of `page` from the character at `from` to the one at `until`,
  // in points of the page.
  Q_INVOKABLE void select(int page, QPointF from, QPointF until);
  // The word of `page` at `point`, in points of the page.
  Q_INVOKABLE void selectWord(int page, QPointF point);
  Q_INVOKABLE void clear();
  // Puts the text on the clipboard.
  Q_INVOKABLE void copy() const;

Q_SIGNALS:
  void fileChanged();
  void changed();

private:
  void ask(int page, QPointF from, QPointF until, bool word);
  void take(const PdfSelectionAnswer &answer);

  QPointer<PdfFile> m_file;
  std::shared_ptr<PdfSelectionQueue> m_queue;
  // The number of the last request, for its answer.
  int m_asked = 0;
  int m_page = -1;
  QList<QRectF> m_bounds;
  QString m_text;
};
