#pragma once

#include <QDateTime>
#include <QString>
#include <QStringView>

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
