#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtQmlIntegration/qqmlintegration.h>

class QEvent;

// NFR-11: the Back key of Android in the window of `overlay`. It closes the
// top popup that closes on Escape. Else it sends Escape to the item with the
// focus. Else, while `active`, it emits activated(). Else the key stays
// unaccepted, and Android leaves the app.
class BackKey : public QObject {
  Q_OBJECT
  QML_ELEMENT
  // The overlay of the window, Overlay.overlay.
  Q_PROPERTY(QQuickItem *overlay READ overlay WRITE setOverlay NOTIFY
                 overlayChanged REQUIRED FINAL)
  // The window has a place to go back to.
  Q_PROPERTY(
      bool active READ isActive WRITE setActive NOTIFY activeChanged FINAL)

public:
  explicit BackKey(QObject *parent = nullptr);

  [[nodiscard]] QQuickItem *overlay() const;
  void setOverlay(QQuickItem *overlay);
  [[nodiscard]] bool isActive() const;
  void setActive(bool active);
  bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
  void overlayChanged();
  void activeChanged();
  void activated();

private:
  bool takePress();
  // Takes a release whose press did not come here, as Qt leaves the app on a
  // release that nobody takes.
  bool takeRelease();
  bool closeTopPopup();
  // True when an item took the Escape key.
  bool sendEscape();

  QPointer<QQuickItem> m_overlay;
  QPointer<QQuickWindow> m_window;
  bool m_active = false;
  // The press of the key was taken, so its release is too.
  bool m_pressTaken = false;
  // The presses of the key with no release yet, until the window goes to the
  // back.
  int m_pressesHeld = 0;
};
