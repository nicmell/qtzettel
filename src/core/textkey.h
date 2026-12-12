#pragma once

#include <QString>
#include <QStringView>

// The form of `text` that comparisons use: Unicode form C, with letter case
// folded.
inline QString comparisonKey(QStringView text) {
  return text.toString()
      .normalized(QString::NormalizationForm_C)
      .toCaseFolded();
}
