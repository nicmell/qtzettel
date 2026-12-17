#pragma once

#include "filestore.h"
#include "pdfengine.h"
#include "pdfoutlinemodel.h"
#include "pdfpagemodel.h"
#include "workspace.h"

#include <QByteArray>
#include <QFuture>
#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>
#include <optional>

// The open document of a workspace while it is a PDF file. A read again of
// the same document with a new stamp, such as after a sync, loads the file
// again with its password, and keeps the rows of its pages.
// NOLINTNEXTLINE(misc-multiple-inheritance)
class PdfFile : public QObject, public QQmlParserStatus {
  Q_OBJECT
  Q_INTERFACES(QQmlParserStatus)
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  // Empty while no file is read.
  Q_PROPERTY(QUrl url READ url NOTIFY urlChanged FINAL)
  Q_PROPERTY(State state READ state NOTIFY stateChanged FINAL)
  // PDF-10: true when the last password did not open the file.
  Q_PROPERTY(
      bool passwordRejected READ passwordRejected NOTIFY stateChanged FINAL)
  Q_PROPERTY(int pageCount READ pageCount NOTIFY pageCountChanged FINAL)
  // The widest width and the tallest height of the pages whose sizes came,
  // in points.
  Q_PROPERTY(
      QSizeF largestPage READ largestPage NOTIFY largestPageChanged FINAL)
  // It goes up at each load and when the pages go, and the URLs of
  // imageSource() with it.
  Q_PROPERTY(int revision READ revision NOTIFY revisionChanged FINAL)
  Q_PROPERTY(PdfPageModel *pages READ pages CONSTANT FINAL)
  // PDF-08: empty until the outline of a load comes.
  Q_PROPERTY(PdfOutlineModel *outline READ outline CONSTANT FINAL)

public:
  enum class State { Loading, Ready, NeedsPassword, Broken, Unsupported };
  Q_ENUM(State)

  explicit PdfFile(QObject *parent = nullptr);
  ~PdfFile() override;

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] QUrl url() const;
  [[nodiscard]] State state() const;
  [[nodiscard]] bool passwordRejected() const;
  [[nodiscard]] int pageCount() const;
  [[nodiscard]] QSizeF largestPage() const;
  [[nodiscard]] int revision() const;
  [[nodiscard]] PdfPageModel *pages() const;
  [[nodiscard]] PdfOutlineModel *outline() const;

  // The image of `page`, from 0, or of its `part`, in fractions of its size.
  // An empty part is the whole page. `dark` inverts the colors.
  Q_INVOKABLE [[nodiscard]] QUrl imageSource(int page, const QRectF &part,
                                             bool dark) const;
  // PDF-10: loads the file again with `password`, while the file needs one.
  Q_INVOKABLE void unlock(const QString &password);
  // The pages from `first` to `last` are in view. The page images, the links
  // and the matches of the other pages wait behind them.
  Q_INVOKABLE void setShownPages(int first, int last) const;
  // The view of `page` is gone: its links and matches that did not come are
  // not wanted.
  Q_INVOKABLE void dropPage(int page);
  // True when an image of `pixels` is over the limits of a page image, so
  // that a second image shows the part in view.
  Q_INVOKABLE [[nodiscard]] static bool isOverLimit(QSizeF pixels);

  // The number of the file in the engine and in the URLs of its images.
  [[nodiscard]] int number() const;

  void classBegin() override;
  // Adds the image provider `pdf` to the QML engine, when it has none.
  void componentComplete() override;

Q_SIGNALS:
  void workspaceChanged();
  void urlChanged();
  void stateChanged();
  void pageCountChanged();
  void largestPageChanged();
  void revisionChanged();
  // PDF-12: the fragment `page=<n>` of an open asks for `page`, from 0.
  void pageRequested(int page);
  // The fragment `search=<term>` of an open asks for a find of `term`.
  void findRequested(const QString &term);

private:
  // A read of the open document.
  struct Read {
    FileStamp stamp;
    // Empty for a file that the engine opens at its URL: README.md, "PDF".
    QByteArray bytes;
  };

  void read();
  // PDF-12: `page=<n>` asks for page n from 1, and `search=<term>` for a find.
  // Another fragment has no effect.
  void requestFragment(const QString &fragment);
  void took(int documentLoad, const QUrl &url,
            const std::expected<Read, QString> &read);
  // A new revision with no pages, so that the find and the selection end.
  void emptyPages();
  void load(bool keepsRows);
  void show(const PdfOpened &opened, bool keepsRows);
  void showPages(int pageCount, QSizeF firstPage, bool keepsRows);
  void askOutline();
  void setUrl(const QUrl &url);
  void setState(State state, bool passwordRejected);

  QPointer<Workspace> m_workspace;
  int m_number;
  PdfPageModel *m_pages;
  PdfOutlineModel *m_outline;
  QUrl m_url;
  State m_state = State::Loading;
  bool m_passwordRejected = false;
  int m_revision = 0;
  // The number of the last read and of the last load, for their answers.
  int m_read = 0;
  int m_load = 0;
  // The documentLoad() of the document that the file shows.
  std::optional<int> m_documentLoad;
  // The documentLoad() whose fragment the file asked for.
  std::optional<int> m_fragmentLoad;
  FileStamp m_stamp;
  // What each load of the document reads, with the password of the user.
  PdfSource m_source;
  QFuture<PdfOpened> m_loading;
};
