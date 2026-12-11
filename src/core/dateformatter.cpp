#include "dateformatter.h"

#include <QLocale>
#include <QStringView>

#include <utility>

namespace {

constexpr QStringView fieldLetters = u"yMdHhmsSEa";
constexpr qsizetype twoDigits = 2;
constexpr int yearsOfACentury = 100;
constexpr int hoursOfHalfADay = 12;
constexpr qsizetype shortName = 3;
constexpr qsizetype longName = 4;

QString number(int value, qsizetype width) {
  return QString::number(value).rightJustified(width, u'0');
}

QLocale namesLocale() { return QLocale::c(); }

QString month(int value, qsizetype count) {
  if (count >= longName) {
    return namesLocale().monthName(value, QLocale::LongFormat);
  }
  if (count == shortName) {
    return namesLocale().monthName(value, QLocale::ShortFormat);
  }
  return number(value, count);
}

QString field(QChar letter, qsizetype count, const QDateTime &dateTime) {
  const QDate date = dateTime.date();
  const QTime time = dateTime.time();
  switch (letter.unicode()) {
  case u'y':
    return count == twoDigits ? number(date.year() % yearsOfACentury, count)
                              : number(date.year(), count);
  case u'M':
    return month(date.month(), count);
  case u'd':
    return number(date.day(), count);
  case u'H':
    return number(time.hour(), count);
  case u'h':
    return number(time.hour() % hoursOfHalfADay == 0
                      ? hoursOfHalfADay
                      : time.hour() % hoursOfHalfADay,
                  count);
  case u'm':
    return number(time.minute(), count);
  case u's':
    return number(time.second(), count);
  case u'S':
    return number(time.msec(), count);
  case u'E':
    return namesLocale().dayName(date.dayOfWeek(), count >= longName
                                                       ? QLocale::LongFormat
                                                       : QLocale::ShortFormat);
  default:
    return time.hour() < hoursOfHalfADay ? namesLocale().amText()
                                         : namesLocale().pmText();
  }
}

// Appends the text of the quote at `start` to `text`, and returns the index
// after the quote.
qsizetype appendQuoted(QStringView pattern, qsizetype start, QString &text) {
  qsizetype index = start + 1;
  if (index < pattern.size() && pattern.at(index) == u'\'') {
    text += u'\'';
    return index + 1;
  }
  while (index < pattern.size()) {
    const QChar character = pattern.at(index);
    const bool quote = character == u'\'';
    if (quote && !pattern.sliced(index).startsWith(u"''")) {
      return index + 1;
    }
    text += character;
    index += quote ? 2 : 1;
  }
  return index;
}

qsizetype runLength(QStringView pattern, qsizetype start) {
  qsizetype end = start + 1;
  while (end < pattern.size() && pattern.at(end) == pattern.at(start)) {
    ++end;
  }
  return end - start;
}

} // namespace

DateFormatter::DateFormatter(QString pattern) : m_pattern(std::move(pattern)) {}

QString DateFormatter::format(const QDateTime &dateTime) const {
  QString text;
  qsizetype index = 0;
  while (index < m_pattern.size()) {
    const QChar letter = m_pattern.at(index);
    if (letter == u'\'') {
      index = appendQuoted(m_pattern, index, text);
    } else if (fieldLetters.contains(letter)) {
      const qsizetype count = runLength(m_pattern, index);
      text += field(letter, count, dateTime);
      index += count;
    } else {
      text += letter;
      ++index;
    }
  }
  return text;
}
