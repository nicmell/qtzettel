#include "triggerdetector.h"

#include <algorithm>
#include <array>

namespace {

struct TriggerText {
  QStringView text;
  Trigger trigger;
};

constexpr std::array triggers{
    TriggerText{.text = u"[[", .trigger = Trigger::NoteLink},
    TriggerText{.text = u"#?", .trigger = Trigger::Tag},
    TriggerText{.text = u"@?", .trigger = Trigger::Author},
    TriggerText{.text = u"::", .trigger = Trigger::Snippet},
};

} // namespace

std::optional<Trigger> TriggerDetector::triggerOf(QStringView before,
                                                  qsizetype typed) {
  if (typed != 1) {
    return std::nullopt;
  }
  const auto *found =
      std::ranges::find_if(triggers, [before](const TriggerText &trigger) {
        return before.endsWith(trigger.text);
      });
  return found == triggers.cend() ? std::nullopt
                                  : std::optional(found->trigger);
}
