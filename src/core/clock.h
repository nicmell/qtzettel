#pragma once

#include <QDateTime>

#include <functional>

// The source of the current time of a type. Tests pass their own.
using Clock = std::function<QDateTime()>;
