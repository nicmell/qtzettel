#include "pdfselection.h"

#include "pdfengine.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QList>
#include <QPdfDocument>
#include <QPdfSelection>
#include <QPolygonF>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <optional>

namespace {

// Half the sides of the squares around a point that find the characters near
// it, in points.
constexpr std::array<qreal, 3> characterReaches{2, 6, 12};

// A request for the engine.
struct SelectionRequest {
  int number = 0;
  int page = -1;
  QPointF from;
  QPointF until;
  // True: the word at `from`.
  bool word = false;
};

qreal distance(QPointF first, QPointF second) {
  return std::hypot(first.x() - second.x(), first.y() - second.y());
}

// Characters of a page, by their indexes in its text.
struct Characters {
  int first = 0;
  int last = -1;
};

// The character of `among` on `page` whose middle is nearest to `point`, or
// -1.
int nearestCharacter(QPdfDocument &pdf, int page, QPointF point,
                     Characters among) {
  int nearest = -1;
  qreal shortest = 0;
  for (int index = among.first; index <= among.last; ++index) {
    const QRectF box =
        pdf.getSelectionAtIndex(page, index, 1).boundingRectangle();
    if (box.isNull()) {
      continue;
    }
    const qreal away = distance(point, box.normalized().center());
    if (nearest < 0 || away < shortest) {
      nearest = index;
      shortest = away;
    }
  }
  return nearest;
}

// The text of `page` from the character at `from` to the character at `to`,
// both in it. Qt PDF adds the last character only when the end is right of its
// middle, which on a turned page has nothing to do with the line.
std::optional<QPdfSelection> rangeOf(QPdfDocument &pdf, int page, QPointF from,
                                     QPointF until) {
  QPdfSelection found = pdf.getSelection(page, from, until);
  if (!found.isValid() || found.startIndex() < 0 ||
      found.endIndex() <= found.startIndex()) {
    return std::nullopt;
  }
  const int first = found.startIndex();
  const int end = found.endIndex();
  const Characters ends{.first = std::max(first, end - 1), .last = end};
  const int last = std::max(nearestCharacter(pdf, page, from, ends),
                            nearestCharacter(pdf, page, until, ends));
  if (last < first) {
    return found;
  }
  return pdf.getSelectionAtIndex(page, first, last - first + 1);
}

// The word of `page` at `point`: the character there, then the boundaries of
// its word in the text of the page.
std::optional<QPdfSelection> wordAt(QPdfDocument &pdf, int page,
                                    QPointF point) {
  int index = -1;
  for (const qreal reach : characterReaches) {
    const QPointF corner(reach, reach);
    const QPdfSelection near =
        pdf.getSelection(page, point - corner, point + corner);
    if (near.isValid() && near.startIndex() >= 0 &&
        near.endIndex() > near.startIndex()) {
      index = nearestCharacter(
          pdf, page, point,
          {.first = near.startIndex(), .last = near.endIndex()});
      break;
    }
  }
  if (index < 0) {
    return std::nullopt;
  }
  const QString text = pdf.getAllText(page).text();
  if (index >= text.size()) {
    return std::nullopt;
  }
  QTextBoundaryFinder words(QTextBoundaryFinder::Word, text);
  words.setPosition(index);
  const bool startsWord =
      words.isAtBoundary() &&
      words.boundaryReasons().testFlag(QTextBoundaryFinder::StartOfItem);
  const qsizetype start = startsWord ? index : words.toPreviousBoundary();
  words.setPosition(index);
  const qsizetype end = words.toNextBoundary();
  if (start < 0 || end <= start) {
    return pdf.getSelectionAtIndex(page, index, 1);
  }
  return pdf.getSelectionAtIndex(page, static_cast<int>(start),
                                 static_cast<int>(end - start));
}

} // namespace

// The request that waits in the queue of the engine, if any. The newest
// request replaces it.
struct PdfSelectionQueue {
  std::mutex mutex;
  // mutex guards it.
  std::optional<SelectionRequest> waiting;
};

// What the engine found for a request.
struct PdfSelectionAnswer {
  int number = 0;
  int page = -1;
  QList<QRectF> bounds;
  QString text;
};

namespace {

PdfSelectionAnswer answerOf(PdfEngine::Document *document,
                            const SelectionRequest &request) {
  PdfSelectionAnswer answer{
      .number = request.number, .page = -1, .bounds = {}, .text = {}};
  if (document == nullptr || request.page < 0 ||
      request.page >= document->pdf.pageCount()) {
    return answer;
  }
  const std::optional<QPdfSelection> selection =
      request.word
          ? wordAt(document->pdf, request.page, request.from)
          : rangeOf(document->pdf, request.page, request.from, request.until);
  if (!selection || !selection->isValid() || selection->text().isEmpty()) {
    return answer;
  }
  answer.page = request.page;
  answer.text = selection->text();
  const QList<QPolygonF> lines = selection->bounds();
  for (const QPolygonF &line : lines) {
    answer.bounds.append(line.boundingRect().normalized());
  }
  return answer;
}

} // namespace

PdfSelection::PdfSelection(QObject *parent)
    : QObject(parent), m_queue(std::make_shared<PdfSelectionQueue>()) {}

PdfSelection::~PdfSelection() = default;

PdfFile *PdfSelection::file() const { return m_file; }

void PdfSelection::setFile(PdfFile *file) {
  if (file == m_file) {
    return;
  }
  if (m_file) {
    disconnect(m_file, nullptr, this, nullptr);
  }
  m_file = file;
  if (m_file) {
    connect(m_file, &PdfFile::revisionChanged, this, &PdfSelection::clear);
  }
  clear();
  Q_EMIT fileChanged();
}

int PdfSelection::page() const { return m_page; }

QList<QRectF> PdfSelection::bounds() const { return m_bounds; }

QString PdfSelection::text() const { return m_text; }

void PdfSelection::select(int page, QPointF from, QPointF until) {
  ask(page, from, until, false);
}

void PdfSelection::selectWord(int page, QPointF point) {
  ask(page, point, point, true);
}

void PdfSelection::clear() {
  ++m_asked;
  {
    const std::scoped_lock lock(m_queue->mutex);
    m_queue->waiting.reset();
  }
  take({.number = m_asked, .page = -1, .bounds = {}, .text = {}});
}

void PdfSelection::copy() const {
  if (!m_text.isEmpty()) {
    QGuiApplication::clipboard()->setText(m_text);
  }
}

void PdfSelection::ask(int page, QPointF from, QPointF until, bool word) {
  PdfEngine *engine = PdfEngine::instance();
  if (!m_file || engine == nullptr) {
    return;
  }
  const int number = ++m_asked;
  bool posts = false;
  {
    const std::scoped_lock lock(m_queue->mutex);
    posts = !m_queue->waiting.has_value();
    m_queue->waiting = SelectionRequest{.number = number,
                                        .page = page,
                                        .from = from,
                                        .until = until,
                                        .word = word};
  }
  if (!posts) {
    return;
  }
  engine
      ->run<PdfSelectionAnswer>(
          m_file->number(), PdfEngine::Lane::Visible,
          [queue = m_queue](PdfEngine::Document *document) {
            std::optional<SelectionRequest> request;
            {
              const std::scoped_lock lock(queue->mutex);
              request.swap(queue->waiting);
            }
            return request ? answerOf(document, *request)
                           : PdfSelectionAnswer{};
          })
      .then(this, [this](const PdfSelectionAnswer &answer) { take(answer); });
}

void PdfSelection::take(const PdfSelectionAnswer &answer) {
  if (answer.number != m_asked) {
    return;
  }
  if (answer.page == m_page && answer.bounds == m_bounds &&
      answer.text == m_text) {
    return;
  }
  m_page = answer.page;
  m_bounds = answer.bounds;
  m_text = answer.text;
  Q_EMIT changed();
}
