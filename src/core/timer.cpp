#include "timer.h"

#include <QTimer>

#include <utility>

namespace {

class QtTimer final : public Timer {
public:
  QtTimer() {
    m_timer.setSingleShot(true);
    QObject::connect(&m_timer, &QTimer::timeout, &m_timer, [this] {
      // The action can start the timer again, which replaces m_action while
      // the action runs.
      const std::function<void()> action = std::exchange(m_action, {});
      if (action) {
        action();
      }
    });
  }
  ~QtTimer() override = default;
  Q_DISABLE_COPY_MOVE(QtTimer)

  void start(std::chrono::milliseconds interval,
             std::function<void()> action) override {
    m_action = std::move(action);
    m_timer.start(interval);
  }

  void stop() override { m_timer.stop(); }

private:
  QTimer m_timer;
  std::function<void()> m_action;
};

} // namespace

std::unique_ptr<Timer> makeQtTimer() { return std::make_unique<QtTimer>(); }
