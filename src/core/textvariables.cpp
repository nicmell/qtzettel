#include "textvariables.h"

#include "dateformatter.h"

#include <QRegularExpression>
#include <QRegularExpressionMatch>

using namespace Qt::StringLiterals;

namespace {

QString valueOf(const QRegularExpressionMatch &match,
                const TextVariables &variables) {
  const QStringView pattern = match.capturedView(1);
  if (!pattern.isEmpty()) {
    return DateFormatter(pattern.toString()).format(variables.now);
  }
  const QStringView name = match.capturedView(2);
  if (name == u"title") {
    return variables.title;
  }
  if (name == u"id") {
    return variables.id;
  }
  return variables.fileName;
}

} // namespace

QString replaceVariables(QStringView text, const TextVariables &variables) {
  static const QRegularExpression variable(
      uR"(\$\$(.+?)\$\$|\$(title|id|filename)\$)"_s);
  QString replaced;
  qsizetype copied = 0;
  for (const QRegularExpressionMatch &match : variable.globalMatchView(text)) {
    replaced += text.sliced(copied, match.capturedStart() - copied);
    replaced += valueOf(match, variables);
    copied = match.capturedEnd();
  }
  replaced += text.sliced(copied);
  return replaced;
}
