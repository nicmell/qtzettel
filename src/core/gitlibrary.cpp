#include "gitlibrary.h"

#include <QDebug>

#include <git2/errors.h>
#include <git2/global.h>

GitLibrary::GitLibrary() {
  if (git_libgit2_init() < 0) {
    qWarning() << "libgit2 failed to initialize:" << git_error_last()->message;
  }
}

GitLibrary::~GitLibrary() { git_libgit2_shutdown(); }
