#pragma once

#include <QDateTime>
#include <QString>

// Formats a date with a pattern of the letters of SimpleDateFormat of Java: y,
// M, d, H, h, m, s, S, E and a. The count of a letter sets the width: MM is 03,
// MMM is Mar, EE is Thu. Text in single quotes is literal, and two single
// quotes give one. Other characters copy through. The names of months and days
// are English in every locale.
class DateFormatter {
public:
  explicit DateFormatter(QString pattern);

  [[nodiscard]] QString format(const QDateTime &dateTime) const;

private:
  QString m_pattern;
};
