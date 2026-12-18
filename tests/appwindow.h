#pragma once

#include "appconfiguration.h"
#include "appdata.h"
#include "formatregistry.h"
#include "formats.h"
#include "formatviews.h"
#include "githubcontroller.h"
#include "notesession.h"
#include "secretstore.h"
#include "synccontroller.h"
#include "syncservice.h"
#include "testhelpers.h"
#include "timer.h"
#include "workspace.h"

#include <QColor>
#include <QFont>
#include <QImage>
#include <QLatin1StringView>
#include <QList>
#include <QNetworkAccessManager>
#include <QPainter>
#include <QPdfWriter>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRect>
#include <QRectF>
#include <QRegularExpression>
#include <QSize>
#include <QString>
#include <QTest>
#include <QUrl>
#include <QVariant>

#include <expected>
#include <functional>

// The main window of the app on a data folder of the test, and the helpers of
// the test programs that load it.

// The base URL of an API of GitHub that answers nothing.
inline QUrl noGitHub() { return QUrl(QStringLiteral("http://127.0.0.1:1")); }

// The objects of the main window, on a data folder of the test.
class App {
public:
  // The formats of a test, next to the ones of the app.
  using TestFormats = std::function<std::expected<void, QString>(
      FormatRegistry &, FormatViews &)>;

  // `gitHub` is the base URL of the API of GitHub.
  explicit App(const AppData &data, const QUrl &gitHub = noGitHub(),
               const TestFormats &testFormats = {})
      : m_formats(formatsOf(m_views, testFormats, m_formatError)),
        m_workspace(data.path(), m_formats, thursdayMorning),
        m_configuration(data.configurationPath()),
        m_service(SyncContext{.dataFolder = data.path(),
                              .host = &m_workspace,
                              .secrets = &m_secrets,
                              .clock = thursdayMorning,
                              .timers = makeQtTimer,
                              .progress = {}}),
        m_sync(&m_workspace, &m_service, &m_secrets),
        m_github({.workspace = &m_workspace,
                  .service = &m_service,
                  .sync = &m_sync,
                  .secrets = &m_secrets,
                  .configuration = &m_configuration,
                  .client = GitHubClient(&m_network, gitHub)}) {
    m_workspace.setViews(&m_views);
  }

  Workspace &workspace() { return m_workspace; }
  AppConfiguration &configuration() { return m_configuration; }
  SyncController &sync() { return m_sync; }
  SyncService &service() { return m_service; }
  GitHubController &github() { return m_github; }
  [[nodiscard]] const MemoryStore &secrets() const { return m_secrets; }
  MemoryStore &secrets() { return m_secrets; }
  // The session of the note pane, after load().
  [[nodiscard]] NoteSession *session() const {
    return m_engine.rootObjects().isEmpty() ? nullptr
                                            : m_engine.rootObjects()
                                                  .constFirst()
                                                  ->findChild<NoteSession *>();
  }

  // The refusal of a format of the app or of the test, or an empty string.
  [[nodiscard]] const QString &formatError() const { return m_formatError; }

  QQuickWindow *load(QSize size) {
    m_engine.setInitialProperties(
        {{QStringLiteral("width"), size.width()},
         {QStringLiteral("height"), size.height()},
         {QStringLiteral("workspace"), QVariant::fromValue(&m_workspace)},
         {QStringLiteral("configuration"),
          QVariant::fromValue(&m_configuration)},
         {QStringLiteral("formats"), QVariant::fromValue(&m_views)},
         {QStringLiteral("sync"), QVariant::fromValue(&m_sync)},
         {QStringLiteral("github"), QVariant::fromValue(&m_github)}});
    m_engine.loadFromModule(QStringLiteral("QtZettel"), QStringLiteral("Main"));
    if (m_engine.rootObjects().size() != 1) {
      return nullptr;
    }
    return qobject_cast<QQuickWindow *>(m_engine.rootObjects().constFirst());
  }

private:
  static FormatRegistry formatsOf(FormatViews &views,
                                  const TestFormats &testFormats,
                                  QString &error) {
    FormatRegistry formats;
    auto added = addFormats(formats, views);
    if (added && testFormats) {
      added = testFormats(formats, views);
    }
    if (!added) {
      error = added.error();
    }
    return formats;
  }

  // The views and the formats go before the workspace that uses them.
  QString m_formatError;
  FormatViews m_views;
  FormatRegistry m_formats;
  Workspace m_workspace;
  AppConfiguration m_configuration;
  MemoryStore m_secrets;
  SyncService m_service;
  SyncController m_sync;
  QNetworkAccessManager m_network;
  GitHubController m_github;
  // The window goes before the objects that it shows.
  QQmlApplicationEngine m_engine;
};

inline QRectF sceneRect(const QQuickItem *item) {
  return item->mapRectToScene(item->boundingRect());
}

inline void click(QQuickWindow *window, const QQuickItem *item) {
  QTest::mouseClick(window, Qt::LeftButton, {},
                    item->mapToScene(item->boundingRect().center()).toPoint());
}

// The visible items of `root` and below it.
inline QList<QQuickItem *> visibleTree(QQuickItem *root) {
  QList<QQuickItem *> items{root};
  for (qsizetype next = 0; next < items.size(); ++next) {
    const QList<QQuickItem *> children = items.at(next)->childItems();
    for (QQuickItem *child : children) {
      if (child->isVisible()) {
        items.append(child);
      }
    }
  }
  return items;
}

// Writes the note `Viewer/dialect.md` with each element of the dialect, and
// the image and the PDF file that it shows.
inline bool writeDialect(const AppData &data, const Repository &repository) {
  QImage picture(240, 120, QImage::Format_ARGB32);
  picture.fill(QColor(QStringLiteral("#3A7BD5")));
  if (!data.put(repository, QStringLiteral("Viewer/dialect.md"),
                "---\ntags: [demo, viewer]\n---\n# The dialect\n\n[TOC]\n\n"
                "Text with **bold**, *italic*, ~~struck~~, ^raised^, "
                "~lowered~, ==marked==, ||hidden||, `code`, $x^2$, "
                "#3A7BD5, #tag, @author, ${tags}$ and a footnote[^1].\n"
                "Links: [[Plan]], [[Missing note]], [web](https://example.com) "
                "and [heading](#lists).\n\n"
                "## Lists\n\n- one\n  - nested\n- two\n\n1. first\n"
                "2. second\n\n- [ ] open task\n- [x] done task\n\n"
                "> A quote with *style*.\n\n"
                "```cpp\nint main() { return 0; } // a long line of code "
                "that is wider than the column of the viewer\n```\n\n"
                "$$\nE = mc^2\n$$\n\n"
                "| Name | Value | Note |\n|---|---:|:---:|\n"
                "| alpha | 1 | first row of the table |\n"
                "| beta | 22 | second |\n\n"
                "![A blue picture](picture.png)\n\n![A PDF page](page.pdf)\n\n"
                "---\n\n[^1]: The text of the footnote.\n")) {
    return false;
  }
  if (!picture.save(
          data.filePath(repository, QStringLiteral("Viewer/picture.png")))) {
    return false;
  }
  QPdfWriter pdf(data.filePath(repository, QStringLiteral("Viewer/page.pdf")));
  QPainter painter(&pdf);
  QFont font = painter.font();
  font.setPointSize(48);
  painter.setFont(font);
  painter.drawText(QRect(0, 0, pdf.width(), pdf.height() / 4), Qt::AlignCenter,
                   QStringLiteral("A page of a PDF file"));
  return painter.end();
}

// Clicks the search button of the notes list, and types `text` in the field.
inline bool typeSearch(QQuickWindow *window, QLatin1StringView text) {
  auto *button =
      window->findChild<QQuickItem *>(QStringLiteral("searchButton"));
  auto *field = window->findChild<QQuickItem *>(QStringLiteral("searchField"));
  if (button == nullptr || field == nullptr) {
    return false;
  }
  click(window, button);
  if (!QTest::qWaitFor([field] { return field->hasActiveFocus(); })) {
    return false;
  }
  for (const char character : text) {
    QTest::keyClick(window, character);
  }
  return true;
}

// Makes each warning fail the test but two. Under load, Qt warns the first
// when an animation of a control stops (3 of 360 runs of
// tst_app::openedNoteStartsAtItsTop with 12 runs at a time). On macOS the
// offscreen platform has no font family "Sans Serif", and Qt warns the second
// once.
inline void failOnUnexpectedWarnings() {
  QTest::failOnWarning(QRegularExpression(QStringLiteral(
      "^(?!QUnifiedTimer::stopAnimationDriver: driver is not running$|"
      "Populating font family aliases took \\d+ ms\\. "
      "Replace uses of missing font family \"Sans Serif\")")));
}
