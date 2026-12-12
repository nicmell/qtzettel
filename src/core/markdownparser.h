#pragma once

#include "markdowndocument.h"

#include <QStringView>

enum class InlineMath {
  On,
  // VIEW-11: `$` never starts a formula.
  Off,
};

// D3: reads a note with md4c, then reads tags, authors, variables and color
// samples in its text.
class MarkdownParser {
public:
  static MarkdownDocument parse(QStringView text,
                                InlineMath inlineMath = InlineMath::On);
};
