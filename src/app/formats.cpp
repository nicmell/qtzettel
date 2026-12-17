#include "formats.h"

#include "markdownformat.h"
#include "markdownview.h"

#ifdef QTZETTEL_FORMAT_CSV
#include "csvdocumentformat.h"
#endif

#include <memory>

std::expected<void, QString> addFormats(FormatRegistry &registry,
                                        FormatViews &views) {
  if (auto added = registry.add(std::make_unique<MarkdownFormat>()); !added) {
    return added;
  }
  if (auto added = views.add(markdownView()); !added) {
    return added;
  }
#ifdef QTZETTEL_FORMAT_CSV
  if (auto added = registry.add(std::make_unique<CsvDocumentFormat>());
      !added) {
    return added;
  }
#endif
  return {};
}
