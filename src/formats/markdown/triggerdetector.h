#pragma once

#include <QStringView>

#include <optional>

// EDIT-15: what a typed trigger of edit mode opens.
enum class Trigger {
  // `[[`: a picker of notes that inserts a link.
  NoteLink,
  // `#?`
  Tag,
  // `@?`
  Author,
  // `::`
  Snippet,
};

class TriggerDetector {
public:
  TriggerDetector() = delete;

  // The length of the text of each trigger.
  static constexpr qsizetype length = 2;

  // The trigger that ends `before`, the text before the cursor, after an edit
  // that added `typed` characters. A paste, or a word of an input method,
  // fires nothing.
  static std::optional<Trigger> triggerOf(QStringView before, qsizetype typed);
};
