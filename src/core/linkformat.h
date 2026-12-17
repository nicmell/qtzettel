#pragma once

// LINK-12: the formats of the note links that edit mode inserts.
enum class LinkFormat {
  // `[[filename]]`
  WikiName,
  // `[[filename|title]]`
  WikiNameAndTitle,
  // `[title](filename.md)`
  Markdown,
};
