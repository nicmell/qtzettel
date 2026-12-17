#include "csvreader.h"

CsvReader::CsvReader(QStringView text, CsvSeparator separator, CsvQuotes quotes)
    : m_text(text), m_separator(separatorCharacter(separator)),
      m_quotes(quotes) {}

std::optional<CsvRecord> CsvReader::next() {
  if (m_finished) {
    return std::nullopt;
  }
  ++m_record;
  CsvRecord record;
  record.start = m_position;
  while (true) {
    const std::optional<CsvField> field = readField(record.fields.size() + 1);
    if (!field) {
      m_finished = true;
      return std::nullopt;
    }
    record.fields.append(*field);
    if (m_position == m_text.size() || m_text[m_position] != m_separator) {
      break;
    }
    ++m_position;
  }
  record.length = m_position - record.start;
  record.lineEndLength = lineEndLengthAt(m_position);
  m_position += record.lineEndLength;
  m_finished = m_position == m_text.size();
  return record;
}

std::optional<CsvField> CsvReader::readField(qsizetype fieldNumber) {
  const qsizetype start = m_position;
  const bool quoted = m_quotes != CsvQuotes::None &&
                      m_position < m_text.size() && m_text[m_position] == u'"';
  const std::optional<CsvError::Kind> error =
      quoted ? skipQuotedField() : skipPlainField();
  if (error) {
    m_error =
        CsvError{.kind = *error, .record = m_record, .field = fieldNumber};
    return std::nullopt;
  }
  return CsvField{.start = start, .length = m_position - start};
}

std::optional<CsvError::Kind> CsvReader::skipPlainField() {
  for (; !endsField(m_position); ++m_position) {
    if (m_quotes != CsvQuotes::None && m_text[m_position] == u'"') {
      return CsvError::Kind::StrayQuote;
    }
  }
  return std::nullopt;
}

std::optional<CsvError::Kind> CsvReader::skipQuotedField() {
  ++m_position;
  while (m_position < m_text.size()) {
    const QChar character = m_text[m_position];
    if (m_quotes == CsvQuotes::Backslash && character == u'\\') {
      m_position = qMin(m_position + 2, m_text.size());
      continue;
    }
    if (character != u'"') {
      ++m_position;
      continue;
    }
    if (m_quotes == CsvQuotes::Doubled && m_position + 1 < m_text.size() &&
        m_text[m_position + 1] == u'"') {
      m_position += 2;
      continue;
    }
    ++m_position;
    return endsField(m_position) ? std::nullopt
                                 : std::optional(CsvError::Kind::OpenQuote);
  }
  return CsvError::Kind::OpenQuote;
}

bool CsvReader::endsField(qsizetype position) const {
  if (position == m_text.size()) {
    return true;
  }
  const QChar character = m_text[position];
  return character == m_separator || character == u'\n' || character == u'\r';
}

qsizetype CsvReader::lineEndLengthAt(qsizetype position) const {
  if (position == m_text.size()) {
    return 0;
  }
  if (m_text[position] == u'\r' && position + 1 < m_text.size() &&
      m_text[position + 1] == u'\n') {
    return 2;
  }
  return 1;
}

QString csvValue(QStringView field, CsvQuotes quotes) {
  if (quotes == CsvQuotes::None || field.size() < 2 || field.front() != u'"') {
    return field.toString();
  }
  const char16_t escape = quotes == CsvQuotes::Doubled ? u'"' : u'\\';
  const QStringView inner = field.sliced(1, field.size() - 2);
  QString value;
  value.reserve(inner.size());
  for (qsizetype at = 0; at < inner.size(); ++at) {
    if (inner[at] == escape && at + 1 < inner.size()) {
      ++at;
    }
    value.append(inner[at]);
  }
  return value;
}
