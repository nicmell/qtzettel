#pragma once

#include <QtClassHelperMacros>

// Keeps libgit2 initialized while it exists.
class GitLibrary {
public:
  GitLibrary();
  ~GitLibrary();
  Q_DISABLE_COPY_MOVE(GitLibrary)
};
