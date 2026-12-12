#pragma once

#include <QByteArray>
#include <QFile>
#include <QString>

#include <git2/common.h>
#include <git2/config.h>
#include <git2/repository.h>

#include <algorithm>
#include <array>

// Points each search path of libgit2 for configuration files at `emptyFolder`,
// so that no configuration of the user changes a result.
inline bool isolateGitConfiguration(const QString &emptyFolder) {
  const QByteArray folder = QFile::encodeName(emptyFolder);
  constexpr std::array levels{GIT_CONFIG_LEVEL_PROGRAMDATA,
                              GIT_CONFIG_LEVEL_SYSTEM, GIT_CONFIG_LEVEL_XDG,
                              GIT_CONFIG_LEVEL_GLOBAL};
  return std::ranges::all_of(levels, [&folder](git_config_level_t level) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    return git_libgit2_opts(GIT_OPT_SET_SEARCH_PATH, level,
                            folder.constData()) == 0;
  });
}

// A bare repository at `path` whose HEAD names `branch`.
inline bool makeBareRemote(const QString &path, const char *branch = "main") {
  git_repository_init_options options{};
  if (git_repository_init_options_init(
          &options, GIT_REPOSITORY_INIT_OPTIONS_VERSION) != 0) {
    return false;
  }
  options.flags = GIT_REPOSITORY_INIT_BARE | GIT_REPOSITORY_INIT_MKPATH;
  options.initial_head = branch;
  git_repository *made = nullptr;
  const int error = git_repository_init_ext(
      &made, QFile::encodeName(path).constData(), &options);
  git_repository_free(made);
  return error == 0;
}
