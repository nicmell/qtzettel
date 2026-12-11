#include "dateformatter.h"

#include <QDateTime>
#include <QLocale>
#include <QTest>
#include <QtClassHelperMacros>

using namespace Qt::StringLiterals;

namespace {

QDateTime thursdayMorning() { return {QDate(2026, 3, 5), QTime(9, 15, 7)}; }

class DefaultLocale {
public:
  explicit DefaultLocale(const QLocale &locale) { QLocale::setDefault(locale); }
  ~DefaultLocale() { QLocale::setDefault(m_previous); }
  Q_DISABLE_COPY_MOVE(DefaultLocale)

private:
  QLocale m_previous;
};

} // namespace

class tst_DateFormatter : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void quotedTextInAPatternIsLiteral_data();
  void quotedTextInAPatternIsLiteral();
  void monthAndMinuteLettersDiffer();
  void monthNameIsEnglishInEveryLocale();
};

void tst_DateFormatter::quotedTextInAPatternIsLiteral_data() {
  QTest::addColumn<QString>("pattern");
  QTest::addColumn<QString>("formatted");
  QTest::newRow("quoted word") << u"'Entry 'yyyy"_s << u"Entry 2026"_s;
  QTest::newRow("two quotes in quoted text")
      << u"'o''clock' HH"_s << u"o'clock 09"_s;
  QTest::newRow("two quotes alone") << u"yyyy''MM"_s << u"2026'03"_s;
}

void tst_DateFormatter::quotedTextInAPatternIsLiteral() {
  QFETCH(QString, pattern);
  QFETCH(QString, formatted);
  QCOMPARE(DateFormatter(pattern).format(thursdayMorning()), formatted);
}

void tst_DateFormatter::monthAndMinuteLettersDiffer() {
  QCOMPARE(DateFormatter(u"MM mm"_s).format(thursdayMorning()), u"03 15"_s);
}

void tst_DateFormatter::monthNameIsEnglishInEveryLocale() {
  const DefaultLocale italian(QLocale(QLocale::Italian, QLocale::Italy));
  QCOMPARE(DateFormatter(u"EE d MMM"_s).format(thursdayMorning()),
           u"Thu 5 Mar"_s);
}

QTEST_GUILESS_MAIN(tst_DateFormatter)
#include "tst_dateformatter.moc"
