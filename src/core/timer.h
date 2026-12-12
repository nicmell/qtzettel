#pragma once

#include <QtClassHelperMacros>

#include <chrono>
#include <functional>
#include <memory>

// A single-shot timer of a type that waits. Tests pass their own.
class Timer {
public:
  Timer() = default;
  virtual ~Timer() = default;
  Q_DISABLE_COPY_MOVE(Timer)

  // Calls `action` once after `interval`, on the thread of the call. A start
  // of an active timer starts it again.
  virtual void start(std::chrono::milliseconds interval,
                     std::function<void()> action) = 0;
  virtual void stop() = 0;
};

using TimerFactory = std::function<std::unique_ptr<Timer>()>;

// A timer of Qt.
std::unique_ptr<Timer> makeQtTimer();
