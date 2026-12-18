#include "backkey.h"

#include <QCoreApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QList>
#include <QMetaObject>
#include <QVariant>

#include <limits>

namespace {

// QQuickPopup::CloseOnEscape, of a private header.
constexpr int closeOnEscape = 0x010;

} // namespace

BackKey::BackKey(QObject *parent) : QObject(parent) {}

QQuickItem *BackKey::overlay() const { return m_overlay; }

void BackKey::setOverlay(QQuickItem *overlay) {
  if (overlay == m_overlay) {
    return;
  }
  if (m_window != nullptr) {
    m_window->removeEventFilter(this);
  }
  m_overlay = overlay;
  m_window = overlay != nullptr ? overlay->window() : nullptr;
  if (m_window != nullptr) {
    m_window->installEventFilter(this);
  }
  Q_EMIT overlayChanged();
}

bool BackKey::isActive() const { return m_active; }

void BackKey::setActive(bool active) {
  if (active == m_active) {
    return;
  }
  m_active = active;
  Q_EMIT activeChanged();
}

bool BackKey::eventFilter(QObject *watched, QEvent *event) {
  if (event->type() == QEvent::WindowDeactivate) {
    m_pressesHeld = 0;
    m_pressTaken = false;
  }
  const bool press = event->type() == QEvent::KeyPress;
  const auto *key = press || event->type() == QEvent::KeyRelease
                        ? dynamic_cast<const QKeyEvent *>(event)
                        : nullptr;
  if (key == nullptr || key->key() != Qt::Key_Back) {
    return QObject::eventFilter(watched, event);
  }
  bool taken = m_pressTaken;
  // A held key repeats its press and release: the first press did the step.
  if (!key->isAutoRepeat()) {
    taken = press ? takePress() : takeRelease();
  }
  if (taken) {
    event->accept();
  }
  return taken;
}

bool BackKey::takePress() {
  const bool again = m_pressesHeld > 0;
  ++m_pressesHeld;
  // On Android 15 one press can come twice before its release.
  if (again) {
    return m_pressTaken;
  }
  m_pressTaken = closeTopPopup() || sendEscape();
  if (!m_pressTaken && m_active) {
    m_pressTaken = true;
    Q_EMIT activated();
  }
  return m_pressTaken;
}

bool BackKey::takeRelease() {
  if (m_pressesHeld == 0) {
    return true;
  }
  const bool taken = m_pressTaken;
  --m_pressesHeld;
  if (m_pressesHeld == 0) {
    m_pressTaken = false;
  }
  return taken;
}

bool BackKey::sendEscape() {
  if (m_window == nullptr || m_window->activeFocusItem() == nullptr) {
    return false;
  }
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
  QCoreApplication::sendEvent(m_window, &press);
  QKeyEvent release(QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
  QCoreApplication::sendEvent(m_window, &release);
  return press.isAccepted();
}

bool BackKey::closeTopPopup() {
  if (m_overlay == nullptr) {
    return false;
  }
  QObject *top = nullptr;
  qreal topZ = std::numeric_limits<qreal>::lowest();
  const QList<QQuickItem *> items = m_overlay->childItems();
  for (const QQuickItem *item : items) {
    QObject *popup = item->parent();
    if (!item->isVisible() || popup == nullptr ||
        popup->inherits("QQuickToolTip") ||
        !popup->property("visible").toBool() ||
        (popup->property("closePolicy").toInt() & closeOnEscape) == 0) {
      continue;
    }
    if (item->z() >= topZ) {
      topZ = item->z();
      top = popup;
    }
  }
  if (top == nullptr) {
    return false;
  }
  // A dialog rejects on Escape.
  if (top->metaObject()->indexOfMethod("reject()") >= 0) {
    QMetaObject::invokeMethod(top, "reject");
  } else {
    QMetaObject::invokeMethod(top, "close");
  }
  return true;
}
