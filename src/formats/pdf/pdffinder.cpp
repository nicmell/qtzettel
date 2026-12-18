#include "pdffinder.h"

#include "pdfengine.h"

#include <QPdfDocument>
#include <QPdfSelection>

#include <algorithm>
#include <iterator>

namespace {

// The matches of `term` in the text of `page`, in any letter case.
QList<PdfTextRun> runsOf(PdfEngine::Document *document, int page,
                         const QString &term) {
  QList<PdfTextRun> runs;
  if (document == nullptr || page >= document->pdf.pageCount()) {
    return runs;
  }
  const QString text = document->pdf.getAllText(page).text();
  const auto length = static_cast<int>(term.size());
  // At least the matches: count() also counts the ones that overlap.
  runs.reserve(text.count(term, Qt::CaseInsensitive));
  for (qsizetype found = text.indexOf(term, 0, Qt::CaseInsensitive); found >= 0;
       found = text.indexOf(term, found + length, Qt::CaseInsensitive)) {
    runs.append({.index = static_cast<int>(found), .length = length});
  }
  return runs;
}

} // namespace

PdfFinder::PdfFinder(QObject *parent) : QObject(parent) {}

PdfFinder::~PdfFinder() = default;

PdfFile *PdfFinder::file() const { return m_file; }

void PdfFinder::setFile(PdfFile *file) {
  if (file == m_file) {
    return;
  }
  if (m_file) {
    disconnect(m_file, nullptr, this, nullptr);
  }
  m_file = file;
  if (m_file) {
    connect(m_file, &PdfFile::revisionChanged, this, &PdfFinder::start);
  }
  Q_EMIT fileChanged();
  start();
}

QString PdfFinder::term() const { return m_term; }

void PdfFinder::setTerm(const QString &term) {
  if (term == m_term) {
    return;
  }
  m_term = term;
  Q_EMIT termChanged();
  start();
}

int PdfFinder::fromPage() const { return m_fromPage; }

void PdfFinder::setFromPage(int page) {
  if (page == m_fromPage) {
    return;
  }
  m_fromPage = page;
  Q_EMIT fromPageChanged();
}

int PdfFinder::count() const { return m_count; }

int PdfFinder::current() const {
  const auto found = m_matches.find(m_current.page);
  if (found == m_matches.end()) {
    return -1;
  }
  int before = 0;
  for (auto page = m_matches.begin(); page != found; ++page) {
    before += static_cast<int>(page->second.size());
  }
  return before + m_current.ordinal;
}

bool PdfFinder::running() const { return m_running; }

bool PdfFinder::limited() const { return m_limited; }

int PdfFinder::currentPage() const { return m_current.page; }

QRectF PdfFinder::currentRect() const { return m_currentRect; }

void PdfFinder::next() {
  if (m_matches.empty()) {
    return;
  }
  auto page = m_matches.find(m_current.page);
  if (page == m_matches.end()) {
    moveTo({.page = m_matches.begin()->first, .ordinal = 0});
    return;
  }
  if (m_current.ordinal + 1 < page->second.size()) {
    moveTo({.page = page->first, .ordinal = m_current.ordinal + 1});
    return;
  }
  ++page;
  if (page == m_matches.end()) {
    page = m_matches.begin();
  }
  moveTo({.page = page->first, .ordinal = 0});
}

void PdfFinder::previous() {
  if (m_matches.empty()) {
    return;
  }
  auto page = m_matches.find(m_current.page);
  if (page != m_matches.end() && m_current.ordinal > 0) {
    moveTo({.page = page->first, .ordinal = m_current.ordinal - 1});
    return;
  }
  page = page == m_matches.end() || page == m_matches.begin()
             ? std::prev(m_matches.end())
             : std::prev(page);
  moveTo({.page = page->first,
          .ordinal = static_cast<int>(page->second.size()) - 1});
}

void PdfFinder::start() {
  ++m_run;
  m_matches.clear();
  m_count = 0;
  m_limited = false;
  m_current = {};
  m_currentRect = {};
  const int pages = m_file ? m_file->pageCount() : 0;
  if (m_file) {
    m_file->pages()->clearMatches();
  }
  m_running = !m_term.isEmpty() && pages > 0;
  Q_EMIT matchesChanged();
  Q_EMIT placeChanged();
  if (m_running) {
    read({.page = std::clamp(m_fromPage, 0, pages - 1), .left = pages});
  }
}

void PdfFinder::read(Reading reading) {
  PdfEngine *engine = PdfEngine::instance();
  if (!m_file || engine == nullptr) {
    return;
  }
  engine
      ->run<QList<PdfTextRun>>(
          m_file->number(), PdfEngine::Lane::Find,
          [page = reading.page, term = m_term](PdfEngine::Document *document) {
            return runsOf(document, page, term);
          })
      .then(this, [this, run = m_run, reading](const QList<PdfTextRun> &runs) {
        if (run == m_run) {
          took(reading, runs);
        }
      });
}

void PdfFinder::took(Reading reading, const QList<PdfTextRun> &runs) {
  const int page = reading.page;
  if (!m_file) {
    return;
  }
  QList<PdfTextRun> kept = runs;
  // At maxMatches, the find goes on until it finds one more.
  if (m_count + kept.size() > maxMatches) {
    kept.resize(maxMatches - m_count);
    m_limited = true;
  }
  if (!kept.isEmpty()) {
    m_count += static_cast<int>(kept.size());
    m_matches.insert_or_assign(page, kept);
    m_file->pages()->showMatches(page, kept);
  }
  const int pages = m_file->pageCount();
  m_running = !m_limited && reading.left > 1 && pages > 0;
  if (m_current.page < 0 && !kept.isEmpty()) {
    moveTo({.page = page, .ordinal = 0});
  } else {
    Q_EMIT matchesChanged();
  }
  if (m_running) {
    read({.page = (page + 1) % pages, .left = reading.left - 1});
  }
}

void PdfFinder::moveTo(PdfMatch match) {
  PdfEngine *engine = PdfEngine::instance();
  const auto page = m_matches.find(match.page);
  if (!m_file || engine == nullptr || page == m_matches.end()) {
    return;
  }
  m_current = match;
  m_currentRect = {};
  m_file->pages()->setCurrentMatch(match);
  Q_EMIT matchesChanged();
  Q_EMIT placeChanged();
  const PdfTextRun run = page->second.at(match.ordinal);
  engine
      ->run<QRectF>(m_file->number(), PdfEngine::Lane::Visible,
                    [onPage = match.page, run](PdfEngine::Document *document) {
                      if (document == nullptr ||
                          onPage >= document->pdf.pageCount()) {
                        return QRectF();
                      }
                      return document->pdf
                          .getSelectionAtIndex(onPage, run.index, run.length)
                          .boundingRectangle()
                          .normalized();
                    })
      .then(this, [this, find = m_run, match](const QRectF &rectangle) {
        if (find == m_run && match == m_current) {
          m_currentRect = rectangle;
          Q_EMIT placeChanged();
        }
      });
}
