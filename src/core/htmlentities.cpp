#include "htmlentities.h"

#include <QChar>
#include <QRegularExpression>
#include <QRegularExpressionMatch>

#include <algorithm>
#include <array>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr int decimalBase = 10;
constexpr int hexBase = 16;

constexpr std::array namedEntities{
    std::pair{QStringView(u"amp"), QStringView(u"&")},
    std::pair{QStringView(u"lt"), QStringView(u"<")},
    std::pair{QStringView(u"gt"), QStringView(u">")},
    std::pair{QStringView(u"quot"), QStringView(u"\"")},
    std::pair{QStringView(u"apos"), QStringView(u"'")},
    std::pair{QStringView(u"nbsp"), QStringView(u"\u00a0")},
};

// The character of a numeric entity. One that names no character gives U+FFFD,
// as in CommonMark.
QString characterOf(QStringView number) {
  bool ok = false;
  const bool hex = number.startsWith(u'x') || number.startsWith(u'X');
  const uint value = hex ? number.sliced(1).toUInt(&ok, hexBase)
                         : number.toUInt(&ok, decimalBase);
  const bool valid = ok && value != 0 && value <= QChar::LastValidCodePoint &&
                     !QChar::isSurrogate(value);
  const char32_t codePoint = valid ? value : QChar::ReplacementCharacter;
  return QString::fromUcs4(&codePoint, 1);
}

QString decoded(QStringView entity) {
  const QStringView name = entity.sliced(1, entity.size() - 2);
  if (name.startsWith(u'#')) {
    return characterOf(name.sliced(1));
  }
  const auto *const named = std::ranges::find(
      namedEntities, name, &decltype(namedEntities)::value_type::first);
  return named == namedEntities.end() ? entity.toString()
                                      : named->second.toString();
}

} // namespace

QString decodeEntities(QStringView text) {
  // The entities that md4c gives as MD_TEXT_ENTITY.
  static const QRegularExpression entity(
      uR"(&(?:#[0-9]{1,7}|#[xX][0-9A-Fa-f]{1,6}|[A-Za-z][A-Za-z0-9]{1,47});)"_s);
  QString result;
  qsizetype copied = 0;
  for (const QRegularExpressionMatch &match : entity.globalMatchView(text)) {
    result += text.sliced(copied, match.capturedStart() - copied);
    result += decoded(match.capturedView());
    copied = match.capturedEnd();
  }
  result += text.sliced(copied);
  return result;
}
