#include "formats.h"

#include "markdownformat.h"
#include "markdownview.h"

#ifdef QTZETTEL_FORMAT_CSV
#include "csvdocumentformat.h"
#include "csvview.h"
#endif
#ifdef QTZETTEL_FORMAT_IMAGE
#include "imageformat.h"
#include "imageview.h"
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
  if (auto added = views.add(csvView()); !added) {
    return added;
  }
#endif
#ifdef QTZETTEL_FORMAT_IMAGE
  if (auto added = registry.add(std::make_unique<ImageFormat>()); !added) {
    return added;
  }
  if (auto added = views.add(imageView()); !added) {
    return added;
  }
#endif
  return {};
}
