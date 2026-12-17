#pragma once

#include <QString>
#include <QStringView>

#include <QtTypes>

#include <optional>

// VIEW-02: `text` with the task mark of the list item at the 0-based `line`
// turned, `[ ]` to `[x]`, and `[x]` or `[X]` to `[ ]`. Each other line stays.
// None when the line holds no task mark.
std::optional<QString> withTaskToggled(QStringView text, int line);
// The position in `line` of the mark between the brackets of its task, or
// none for a line that is no task.
std::optional<qsizetype> taskMarkIn(QStringView line);
