# QtZettel

A Qt Quick app.

## Build

QtZettel needs Qt 6.12.0 for macOS with Qt Svg and its Qt Creator, CMake, Ninja, and OpenSSL 3
from Homebrew (`brew install openssl@3`). Use CMake 3.28 to 3.30, or CMake 4.0 or later.

```sh
git clone --recurse-submodules git@github.com:nicmell/qtzettel.git
cd qtzettel
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The app is `build/src/app/QtZettel.app`. If Qt is not on the `PATH`, set `QT_ROOT_DIR` to it,
such as `/opt/qt/6.12.0/macos`.

The presets find OpenSSL at `/opt/homebrew/opt/openssl@3`. A configure without the presets stops
unless it passes `-DOPENSSL_ROOT_DIR=/opt/homebrew/opt/openssl@3`. Without it, CMake can find
another OpenSSL of Homebrew first, such as `openssl@4`, and the project takes only OpenSSL 3.

CMake 3.31 does not work with the presets. It deprecates the CMake versions under 3.10, which
libssh2 and libgit2 ask for, and the presets make that warning an error. CMake 4.0 and later read
`CMAKE_POLICY_VERSION_MINIMUM`, which gives both libraries the policies of CMake 3.10.

The `dev` preset defines `QT_QML_DEBUG`, which the QML live preview in `.mcp.json` needs. Do not
ship that app: when it starts with `-qmljsdebugger`, its QML debug service opens a port.

## Checks

```sh
cmake --workflow --preset gate
```

The gate builds `build-gate/` with AddressSanitizer, UBSan and clang-tidy. Then it runs the tests,
clang-format, clazy, qmlformat and qmllint. The pre-push hook runs it.

## Dependencies

| Dependency | Folder | License |
|---|---|---|
| [QtUiLib](https://github.com/nicmell/qtuilib) | `external/qtuilib` | BSD-3-Clause, the licenses of Qt for the files that come from Qt, and the SIL Open Font License for the Lato font |
| [StorageKit](https://github.com/nicmell/StorageKit) | `external/storagekit` | No license file |
| [libgit2](https://github.com/libgit2/libgit2) | `external/libgit2` | GPL-2.0 with a linking exception, and the licenses in its `COPYING` for the bundled code |
| [libssh2](https://github.com/libssh2/libssh2) | `external/libssh2` | BSD-3-Clause |
| [md4c](https://github.com/mity/md4c) | `external/md4c` | MIT |
| [QtKeychain](https://github.com/frankosterfeld/qtkeychain) | `external/qtkeychain` | BSD-3-Clause |
| Qt 6.12 | installed | LGPL-3.0, GPL or commercial |
| OpenSSL 3 | installed, from Homebrew | Apache-2.0 |
| [Agent skills of Qt](https://github.com/TheQtCompanyRnD/agent-skills) | `.claude/skills`, `.claude/agents` | BSD-3-Clause |

The six libraries in `external/` are git submodules. QtUiLib and StorageKit are pinned to a
commit, and the other four to a release tag: libgit2 `v1.9.7`, libssh2 `libssh2-1.11.1`, md4c
`v0.6.0` and QtKeychain `0.18.0`. The agent skills are a copy of four skills and two agents of
commit `6b14b70`. `git log -- .claude` lists the changes for this project.
