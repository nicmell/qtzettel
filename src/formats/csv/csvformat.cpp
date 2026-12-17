#include "csvformat.h"

namespace {

bool isDigit(QStringView text, qsizetype index) {
  return index < text.size() && text[index] >= u'0' && text[index] <= u'9';
}

qsizetype afterSign(QStringView text, qsizetype index) {
  return index < text.size() && (text[index] == u'+' || text[index] == u'-')
             ? index + 1
             : index;
}

qsizetype afterDigits(QStringView text, qsizetype index) {
  while (isDigit(text, index)) {
    ++index;
  }
  return index;
}

} // namespace

bool isCsvNumber(QStringView value, CsvDecimal decimal) {
  const QStringView text = value.trimmed();
  const qsizetype integerStart = afterSign(text, 0);
  qsizetype index = afterDigits(text, integerStart);
  qsizetype digits = index - integerStart;
  if (index < text.size() && text[index] == decimalCharacter(decimal)) {
    const qsizetype fractionStart = index + 1;
    index = afterDigits(text, fractionStart);
    digits += index - fractionStart;
  }
  if (digits == 0) {
    return false;
  }
  if (index < text.size() && (text[index] == u'e' || text[index] == u'E')) {
    index = afterSign(text, index + 1);
    if (!isDigit(text, index)) {
      return false;
    }
    index = afterDigits(text, index);
  }
  return index == text.size();
}
