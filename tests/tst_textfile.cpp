#include "testhelpers.h"
#include "textfile.h"

#include <QByteArray>
#include <QTest>

using namespace Qt::StringLiterals;

class tst_TextFile : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void saveKeepsCrlfLineEndings();
  void strayCarriageReturnSurvivesASave();
  void fileThatASaveCannotKeepOpensReadOnly_data();
  void fileThatASaveCannotKeepOpensReadOnly();
  void saveKeepsTheByteOrderMark();
  void utf16NoteSavesInUtf16();
  void emptyNoteKeepsItsByteOrderMark();
};

void tst_TextFile::saveKeepsCrlfLineEndings() {
  const DecodedText note = decodeText("a\r\nb\r\n");

  const auto saved = encodeText(note.text + u"c\n"_s, note.file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(*saved, "a\r\nb\r\nc\r\n"_ba);
}

void tst_TextFile::strayCarriageReturnSurvivesASave() {
  const DecodedText note = decodeText("a\r\r\nb\r\n");

  const auto saved = encodeText(note.text + u"c\n"_s, note.file);

  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(*saved, "a\r\r\nb\r\nc\r\n"_ba);
}

void tst_TextFile::fileThatASaveCannotKeepOpensReadOnly_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::newRow("Latin-1 with no byte order mark") << "caf\xe9\n"_ba;
  QTest::newRow("UTF-16 with an odd byte count") << "\xFF\xFE"
                                                    "A\x00\n\x00"
                                                    "B"_ba;
  QTest::newRow("LF with one CRLF line") << "a\nb\r\nc\n"_ba;
  QTest::newRow("CRLF with one LF line") << "a\r\nb\nc\r\n"_ba;
}

void tst_TextFile::fileThatASaveCannotKeepOpensReadOnly() {
  QFETCH(QByteArray, bytes);
  const DecodedText note = decodeText(bytes);

  QVERIFY(!note.file.lossless);
  QVERIFY(!encodeText(note.text, note.file));
}

void tst_TextFile::saveKeepsTheByteOrderMark() {
  const DecodedText note = decodeText("\xEF\xBB\xBF# Ideas\n");

  const auto saved = encodeText(note.text + u"more\n"_s, note.file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(*saved, "\xEF\xBB\xBF# Ideas\nmore\n"_ba);
}

void tst_TextFile::utf16NoteSavesInUtf16() {
  const DecodedText note = decodeText("\xFF\xFE\xE9\x00\r\x00\n\x00"_ba);

  const auto saved = encodeText(note.text + u"b\n"_s, note.file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(*saved, "\xFF\xFE\xE9\x00\r\x00\n\x00"
                   "b\x00\r\x00\n\x00"_ba);
}

void tst_TextFile::emptyNoteKeepsItsByteOrderMark() {
  const DecodedText note = decodeText("\xEF\xBB\xBF");

  const auto saved = encodeText(QString(), note.file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(*saved, "\xEF\xBB\xBF"_ba);
}

QTEST_GUILESS_MAIN(tst_TextFile)
#include "tst_textfile.moc"
