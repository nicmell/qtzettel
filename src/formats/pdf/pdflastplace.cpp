#include "pdflastplace.h"

#include "pdfformat.h"

#include <QJsonObject>
#include <QUuid>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <expected>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// The zoom modes of PdfViewState.ZoomMode.
constexpr int zoomModes = 3;
constexpr int quarterTurn = 90;
constexpr int fullTurn = 360;

bool same(qreal first, qreal second) {
  constexpr qreal apart = 1e-6;
  return std::abs(first - second) < apart;
}

} // namespace

PdfLastPlace::PdfLastPlace(QObject *parent) : QObject(parent) {
  m_write.setSingleShot(true);
  m_write.setInterval(1s);
  connect(&m_write, &QTimer::timeout, this, &PdfLastPlace::write);
}

Workspace *PdfLastPlace::workspace() const { return m_workspace; }

void PdfLastPlace::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this,
            &PdfLastPlace::read);
    // The place goes to the path that it is for, before a rename or a move.
    connect(m_workspace, &Workspace::aboutToChangeDocument, this, [this] {
      if (m_write.isActive()) {
        m_write.stop();
        write();
      }
    });
  }
  Q_EMIT workspaceChanged();
  read();
}

PdfLastPlace::Place PdfLastPlace::placeOf(const QJsonObject &json) {
  const int turns = json.value(u"rotation"_s).toInt() / quarterTurn;
  const int mode = json.value(u"zoomMode"_s).toInt();
  const qreal scale = json.value(u"scale"_s).toDouble(1);
  return {.page = std::max(0, json.value(u"page"_s).toInt()),
          .offset = std::clamp(json.value(u"offset"_s).toDouble(), 0.0, 1.0),
          .zoomMode = mode >= 0 && mode < zoomModes ? mode : 0,
          .scale = scale > 0 ? scale : 1,
          .rotation = ((turns * quarterTurn % fullTurn) + fullTurn) % fullTurn,
          .dark = json.value(u"dark"_s).toBool()};
}

bool PdfLastPlace::known() const { return m_known; }

int PdfLastPlace::page() const { return m_place.page; }

void PdfLastPlace::setPage(int page) {
  if (page != m_place.page) {
    m_place.page = page;
    Q_EMIT changed();
    writeSoon();
  }
}

qreal PdfLastPlace::offset() const { return m_place.offset; }

void PdfLastPlace::setOffset(qreal offset) {
  if (!same(offset, m_place.offset)) {
    m_place.offset = offset;
    Q_EMIT changed();
    writeSoon();
  }
}

int PdfLastPlace::zoomMode() const { return m_place.zoomMode; }

void PdfLastPlace::setZoomMode(int mode) {
  if (mode != m_place.zoomMode) {
    m_place.zoomMode = mode;
    Q_EMIT changed();
    writeSoon();
  }
}

qreal PdfLastPlace::scale() const { return m_place.scale; }

void PdfLastPlace::setScale(qreal scale) {
  if (!same(scale, m_place.scale)) {
    m_place.scale = scale;
    Q_EMIT changed();
    writeSoon();
  }
}

int PdfLastPlace::rotation() const { return m_place.rotation; }

void PdfLastPlace::setRotation(int rotation) {
  if (rotation != m_place.rotation) {
    m_place.rotation = rotation;
    Q_EMIT changed();
    writeSoon();
  }
}

bool PdfLastPlace::dark() const { return m_place.dark; }

void PdfLastPlace::setDark(bool dark) {
  if (dark != m_place.dark) {
    m_place.dark = dark;
    Q_EMIT changed();
    writeSoon();
  }
}

void PdfLastPlace::read() {
  if (!m_workspace || m_load == m_workspace->documentLoad()) {
    return;
  }
  const int load = m_workspace->documentLoad();
  m_load = load;
  m_write.stop();
  setKnown(false);
  const QString path = m_workspace->documentPath();
  if (path.isEmpty() || m_workspace->documentFormat() != pdfFormatId) {
    return;
  }
  m_workspace
      ->work<QJsonObject>(
          QUuid::fromString(m_workspace->repositoryId()),
          [path](DocumentWork &work) -> std::expected<QJsonObject, QString> {
            if (work.state == nullptr) {
              return QJsonObject();
            }
            return work.state->documentState(path);
          })
      .then(this,
            [this, load](const std::expected<QJsonObject, QString> &stored) {
              if (m_load != load) {
                return;
              }
              // Best effort: a file opens also without its place.
              m_place = placeOf(stored.value_or(QJsonObject()));
              setKnown(true);
              Q_EMIT changed();
              Q_EMIT restored();
              if (!stored) {
                Q_EMIT failed(stored.error());
              }
            });
}

void PdfLastPlace::write() {
  if (!m_workspace || !m_known) {
    return;
  }
  const QString path = m_workspace->documentPath();
  if (path.isEmpty() || m_workspace->documentFormat() != pdfFormatId) {
    return;
  }
  const QJsonObject json{
      {u"page"_s, m_place.page},         {u"offset"_s, m_place.offset},
      {u"zoomMode"_s, m_place.zoomMode}, {u"scale"_s, m_place.scale},
      {u"rotation"_s, m_place.rotation}, {u"dark"_s, m_place.dark}};
  m_workspace
      ->work<void>(
          QUuid::fromString(m_workspace->repositoryId()),
          [path, json](DocumentWork &work) -> std::expected<void, QString> {
            // The place of a file of another repository went before the
            // switch.
            if (work.state == nullptr) {
              return {};
            }
            return work.state->setDocumentState(path, json);
          })
      .then(this, [this](const std::expected<void, QString> &stored) {
        if (!stored) {
          Q_EMIT failed(stored.error());
        }
      });
}

void PdfLastPlace::writeSoon() {
  if (m_known) {
    m_write.start();
  }
}

void PdfLastPlace::setKnown(bool known) {
  if (known != m_known) {
    m_known = known;
    Q_EMIT knownChanged();
  }
}
