#pragma once

#include <QChar>
#include <QString>
#include <QStringView>

#include <algorithm>

// The form of `text` that comparisons use: Unicode form C, with letter case
// folded.
inline QString comparisonKey(QStringView text) {
  return text.toString()
      .normalized(QString::NormalizationForm_C)
      .toCaseFolded();
}

// True when `text` holds a letter or a digit: the mark of a word for the
// counts of a note, for its tags and for the search.
inline bool hasLetterOrNumber(QStringView text) {
  return std::ranges::any_of(text.toUcs4(), [](char32_t character) {
    return QChar::isLetterOrNumber(character);
  });
}
