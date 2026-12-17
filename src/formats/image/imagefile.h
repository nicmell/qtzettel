#pragma once

#include "workspace.h"

#include <QObject>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

// The open image of a workspace: its URL, and what its header says. Each read
// again of the document, such as after a sync, reads the header again.
class ImageFile : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  // Empty while the header is not read.
  Q_PROPERTY(QUrl url READ url NOTIFY changed FINAL)
  // As the image shows, after its EXIF orientation.
  Q_PROPERTY(QSize size READ size NOTIFY changed FINAL)
  Q_PROPERTY(Kind kind READ kind NOTIFY changed FINAL)
  // IMG-05: true when the decoded image is over the memory limit of the
  // image readers.
  Q_PROPERTY(bool tooLarge READ tooLarge NOTIFY changed FINAL)
  // The text that the view shows when the image does not show.
  Q_PROPERTY(QString problem READ problem NOTIFY changed FINAL)

public:
  // Broken: no reader knows the content.
  enum class Kind { None, Still, Animated, Vector, Broken };
  Q_ENUM(Kind)

  explicit ImageFile(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] QUrl url() const;
  [[nodiscard]] QSize size() const;
  [[nodiscard]] Kind kind() const;
  [[nodiscard]] bool tooLarge() const;
  [[nodiscard]] QString problem() const;

  // IMG-05: opens the folder of the image in the file manager of the system.
  Q_INVOKABLE void showInFolder();

Q_SIGNALS:
  void workspaceChanged();
  // Also after a read again of the same file.
  void changed();
  void failed(const QString &message);

private:
  void read();

  QPointer<Workspace> m_workspace;
  QUrl m_url;
  QSize m_size;
  Kind m_kind = Kind::None;
  bool m_tooLarge = false;
  int m_request = 0;
};
