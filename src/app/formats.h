#pragma once

#include "formatregistry.h"
#include "formatviews.h"

#include <QString>

#include <expected>

// Adds each format of the build to `registry`, and its view to `views`. The
// only place that names each format.
std::expected<void, QString> addFormats(FormatRegistry &registry,
                                        FormatViews &views);
