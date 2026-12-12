#pragma once

#include "testhelpers.h"

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QIODevice>
#include <QList>
#include <QString>
#include <QTime>

#include <algorithm>
#include <array>
#include <cmath>

// A generator of numbers from a fixed seed, the same on each platform:
// xorshift64.
class BenchRandom {
public:
  explicit BenchRandom(quint64 seed) : m_state(seed) {}

  quint64 next() {
    m_state ^= m_state << 13U;
    m_state ^= m_state >> 7U;
    m_state ^= m_state << 17U;
    return m_state;
  }

  // A number in [0, 1).
  double unit() {
    return static_cast<double>(next() >> 11U) /
           static_cast<double>(1ULL << 53U);
  }

  // A number in [0, count).
  qsizetype below(qsizetype count) {
    return static_cast<qsizetype>(next() % static_cast<quint64>(count));
  }

private:
  quint64 m_state;
};

// The words of the notes of a bench repository. The first words are the most
// frequent: word 0 is in nearly every note, many times, as "lorem" would be.
class BenchWords {
public:
  explicit BenchWords(quint64 seed) : m_random(seed) {
    static constexpr std::array syllables{"ka", "lo", "mi", "ne", "ru", "sa",
                                          "ti", "vo", "ze", "pa", "do", "fi",
                                          "gu", "he", "jo", "be"};
    m_words.reserve(vocabularySize);
    while (m_words.size() < vocabularySize) {
      QByteArray word;
      for (qsizetype count = 2 + m_random.below(3); count > 0; --count) {
        word += syllables.at(static_cast<size_t>(
            m_random.below(static_cast<qsizetype>(syllables.size()))));
      }
      if (!m_words.contains(word)) {
        m_words.append(word);
      }
    }
  }

  static constexpr qsizetype vocabularySize = 3000;

  [[nodiscard]] const QByteArray &word(qsizetype rank) const {
    return m_words.at(rank);
  }

  // A number in [0, count) from the same generator.
  qsizetype below(qsizetype count) { return m_random.below(count); }

  // A word with a skewed rank: P(rank 0) is about 7% of the words.
  QByteArray next() {
    const double draw = m_random.unit();
    const auto rank = static_cast<qsizetype>(
        std::floor(static_cast<double>(vocabularySize) * draw * draw * draw));
    return m_words.at(std::min(rank, vocabularySize - 1));
  }

  // `count` words in paragraphs of about 100 words.
  QByteArray paragraphs(int count) {
    QByteArray text;
    for (int index = 0; index < count; ++index) {
      text += next();
      text += (index % 100 == 99) ? "\n\n" : " ";
    }
    return text;
  }

private:
  BenchRandom m_random;
  QList<QByteArray> m_words;
};

// The shape of a bench repository.
struct BenchShape {
  int notes = 10000;
  int folders = 10;
  int tags = 1000;
  int wordsPerNote = 300;
};

// Writes the notes of a bench repository in `root`, from the seed of
// `words`: note n is `f<n % folders>/Note <n>.md`, with two tags of
// `shape.tags`, a heading, the words and a link to the next note.
inline bool writeBenchRepository(const QString &root, BenchShape shape,
                                 BenchWords &words) {
  for (int folder = 0; folder < shape.folders; ++folder) {
    if (!QDir().mkpath(root + QStringLiteral("/f") + QString::number(folder))) {
      return false;
    }
  }
  const QDateTime start(QDate(2026, 1, 1), QTime(8, 0));
  for (int note = 0; note < shape.notes; ++note) {
    const QByteArray text =
        "---\ntags: [t" + QByteArray::number(words.below(shape.tags)) + ", t" +
        QByteArray::number(words.below(shape.tags)) + "]\n---\n# " +
        words.next() + ' ' + words.next() + "\n\n" +
        words.paragraphs(shape.wordsPerNote) + "\n\nNext: [[Note " +
        QByteArray::number((note + 1) % shape.notes) + "]]\n";
    const QString path = root + QStringLiteral("/f") +
                         QString::number(note % shape.folders) +
                         QStringLiteral("/Note ") + QString::number(note) +
                         QStringLiteral(".md");
    QFile file(path);
    if (!writeFile(path, text) || !file.open(QIODevice::ReadWrite) ||
        !file.setFileTime(start.addSecs(60LL * note),
                          QFileDevice::FileModificationTime)) {
      return false;
    }
  }
  return true;
}

// A note of about `bytes` bytes: paragraphs of three lines with bold, italic,
// inline code and a wiki link.
inline QByteArray largeNote(qsizetype bytes, BenchWords &words) {
  QByteArray text = "# A large note\n\n";
  text.reserve(bytes + 1024);
  int line = 0;
  while (text.size() < bytes) {
    text += "Some **" + words.next() + "** and *" + words.next() + "* with `" +
            words.next() + "` and [[" + words.next() + "]] " + words.next() +
            '\n';
    if (++line % 3 == 0) {
      text += '\n';
    }
  }
  return text;
}
