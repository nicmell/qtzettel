#include "formats.h"

#include "markdownformat.h"
#include "markdownview.h"

#include <memory>

std::expected<void, QString> addFormats(FormatRegistry &registry,
                                        FormatViews &views) {
  if (auto added = registry.add(std::make_unique<MarkdownFormat>()); !added) {
    return added;
  }
  return views.add(markdownView());
}
