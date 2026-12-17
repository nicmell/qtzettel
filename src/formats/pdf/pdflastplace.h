#pragma once

#include "workspace.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

// PDF-09: the last place of the view in the open PDF file, in the local state
// of its repository. It reads the place at each open of a document, and
// writes it 1 s after the last change and before the document changes.
class PdfLastPlace : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  // False from the open of a document until its place is read. The changes
  // in that time are not kept.
  Q_PROPERTY(bool known READ known NOTIFY knownChanged FINAL)
  // The page at the top of the view, from 0.
  Q_PROPERTY(int page READ page WRITE setPage NOTIFY changed FINAL)
  // The part of that page above the top of the view, from 0 to 1.
  Q_PROPERTY(qreal offset READ offset WRITE setOffset NOTIFY changed FINAL)
  // A PdfViewState.ZoomMode.
  Q_PROPERTY(int zoomMode READ zoomMode WRITE setZoomMode NOTIFY changed FINAL)
  Q_PROPERTY(qreal scale READ scale WRITE setScale NOTIFY changed FINAL)
  // In degrees.
  Q_PROPERTY(int rotation READ rotation WRITE setRotation NOTIFY changed FINAL)
  Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY changed FINAL)

public:
  explicit PdfLastPlace(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] bool known() const;
  [[nodiscard]] int page() const;
  void setPage(int page);
  [[nodiscard]] qreal offset() const;
  void setOffset(qreal offset);
  [[nodiscard]] int zoomMode() const;
  void setZoomMode(int mode);
  [[nodiscard]] qreal scale() const;
  void setScale(qreal scale);
  [[nodiscard]] int rotation() const;
  void setRotation(int rotation);
  [[nodiscard]] bool dark() const;
  void setDark(bool dark);

Q_SIGNALS:
  void workspaceChanged();
  void knownChanged();
  void changed();
  // The place of the open document was read: the properties hold it, or the
  // place of a document that no view left.
  void restored();
  void failed(const QString &message);

private:
  // The place, as the local state keeps it.
  struct Place {
    int page = 0;
    qreal offset = 0;
    int zoomMode = 0;
    qreal scale = 1;
    int rotation = 0;
    bool dark = false;
  };

  [[nodiscard]] static Place placeOf(const QJsonObject &json);
  void read();
  void write();
  void writeSoon();
  void setKnown(bool known);

  QPointer<Workspace> m_workspace;
  bool m_known = false;
  Place m_place;
  // The documentLoad() whose place is read or asked for.
  std::optional<int> m_load;
  QTimer m_write;
};
