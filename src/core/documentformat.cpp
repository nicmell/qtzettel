#include "documentformat.h"

DocumentFormat::~DocumentFormat() = default;

std::optional<MergedFile> DocumentFormat::merged(const FileVersions &) const {
  return std::nullopt;
}
