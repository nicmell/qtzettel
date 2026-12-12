#pragma once

#include "frontmatter.h"

#include <QDateTime>
#include <QString>
#include <QStringView>

#include <optional>

// The values of the variables of a text: $title$, $id$, $filename$, and
// $$<pattern>$$, which gives `now` in a format of QDateTime::toString().
struct TextVariables {
  QString title;
  QString id;
  QString fileName;
  QDateTime now;
};

// `text` with each variable replaced by its value.
QString replaceVariables(QStringView text, const TextVariables &variables);

// FM-05 to FM-07: what the variables of the body of a note show in view mode.
struct NoteVariables {
  Frontmatter frontmatter;
  QString id;
  QString title;
  QString fileName;
  QDateTime modified;
  int openCount = 0;
  int words = 0;
  QDateTime now;
};

// The value of the variable `${name}$` of a note: a built-in variable, else a
// key of the frontmatter, else none. `${$pattern$}$` gives `now` in a format of
// QDateTime::toString(). Q-34: a list value joins its items with a comma and a
// space.
std::optional<QString> variableValue(QStringView name,
                                     const NoteVariables &note);
