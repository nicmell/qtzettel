#pragma once

#include "pdffile.h"
#include "pdfpagemodel.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

#include <map>

// PDF-07: the find of a term in the text of a PdfFile, one page at a time
// from fromPage on, in the lane Find of the engine. The matches go to the
// pages of the file, and the current match moves over them.
class PdfFinder : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(
      PdfFile *file READ file WRITE setFile NOTIFY fileChanged REQUIRED FINAL)
  // A new term starts a new find, and drops the matches of the old one.
  Q_PROPERTY(QString term READ term WRITE setTerm NOTIFY termChanged FINAL)
  // The page, from 0, where the next find starts.
  Q_PROPERTY(
      int fromPage READ fromPage WRITE setFromPage NOTIFY fromPageChanged FINAL)
  Q_PROPERTY(int count READ count NOTIFY matchesChanged FINAL)
  // The number of the current match in the order of the pages, or -1.
  Q_PROPERTY(int current READ current NOTIFY matchesChanged FINAL)
  // True while pages are left to read.
  Q_PROPERTY(bool running READ running NOTIFY matchesChanged FINAL)
  // True when the file has more than maxMatches matches: the find stopped.
  Q_PROPERTY(bool limited READ limited NOTIFY matchesChanged FINAL)
  // The page of the current match, or -1, and its rectangle in points.
  Q_PROPERTY(int currentPage READ currentPage NOTIFY placeChanged FINAL)
  Q_PROPERTY(QRectF currentRect READ currentRect NOTIFY placeChanged FINAL)

public:
  static constexpr int maxMatches = 10000;

  explicit PdfFinder(QObject *parent = nullptr);
  ~PdfFinder() override;
  Q_DISABLE_COPY_MOVE(PdfFinder)

  [[nodiscard]] PdfFile *file() const;
  void setFile(PdfFile *file);
  [[nodiscard]] QString term() const;
  void setTerm(const QString &term);
  [[nodiscard]] int fromPage() const;
  void setFromPage(int page);
  [[nodiscard]] int count() const;
  [[nodiscard]] int current() const;
  [[nodiscard]] bool running() const;
  [[nodiscard]] bool limited() const;
  [[nodiscard]] int currentPage() const;
  [[nodiscard]] QRectF currentRect() const;

  // After the last match, the first one.
  Q_INVOKABLE void next();
  // Before the first match, the last one.
  Q_INVOKABLE void previous();

Q_SIGNALS:
  void fileChanged();
  void termChanged();
  void fromPageChanged();
  void matchesChanged();
  // The current match moved to another place, and its rectangle came.
  void placeChanged();

private:
  // A page to read, and the number of pages left to read with it.
  struct Reading {
    int page = 0;
    int left = 0;
  };

  void start();
  void read(Reading reading);
  void took(Reading reading, const QList<PdfTextRun> &runs);
  void moveTo(PdfMatch match);

  QPointer<PdfFile> m_file;
  QString m_term;
  int m_fromPage = 0;
  // The number of the find, for the answers of the engine.
  int m_run = 0;
  // The matches of each page that has some, by page.
  std::map<int, QList<PdfTextRun>> m_matches;
  int m_count = 0;
  bool m_running = false;
  bool m_limited = false;
  PdfMatch m_current;
  QRectF m_currentRect;
};
