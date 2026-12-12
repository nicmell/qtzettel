#pragma once

#include <QByteArray>
#include <QFile>
#include <QString>

#include <git2/common.h>
#include <git2/config.h>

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
