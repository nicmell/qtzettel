# QtZettel

A Qt Quick app.

## Build

QtZettel needs Qt 6.12.0 for macOS with Qt Svg and its Qt Creator, CMake, Ninja, OpenSSL 3 from
Homebrew (`brew install openssl@3`), and npm 11.10 or later. Use CMake 3.28 to 3.30, or CMake 4.0 or
later.

```sh
git clone --recurse-submodules git@github.com:nicmell/qtzettel.git
cd qtzettel
(cd external/qtuilib && npm ci --omit=dev)
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The app takes its icons from the npm package `@phosphor-icons/core` of QtUiLib, at the version of
the lock file of QtUiLib. Each checkout runs `npm ci --omit=dev` in `external/qtuilib` one time,
before its first configure. Without the package, the configure stops with a message.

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

## Android

The `android` preset builds the APKs of the app and of the tests for Android arm64-v8a, in
`build-android/`. It needs these parts:

- Qt 6.12.0 for Android arm64-v8a, beside the Qt for macOS. The preset takes its toolchain file
  from `$QT_ROOT_DIR/../android_arm64_v8a`, so `QT_ROOT_DIR` must be set.
- The Android SDK at `ANDROID_HOME`, with the NDK `27.2.12479018`. Qt 6.12.0 for Android is built
  with this NDK.
- JDK 17 or later for Gradle. JDK 17 and JDK 21 work.
- The OpenSSL 3 of [android_openssl](https://github.com/KDAB/android_openssl) of KDAB, in
  `$ANDROID_HOME/android_openssl`. Qt Network loads the same two libraries, `libssl_3.so` and
  `libcrypto_3.so`, so the APK has one OpenSSL. On 2026-12-11 its last commit was `b71f147`, with
  OpenSSL 3.1.8.

```sh
git clone https://github.com/KDAB/android_openssl $ANDROID_HOME/android_openssl
cmake --workflow --preset android
ctest --preset android-device
```

The workflow `android` configures and builds `build-android/`. Then it runs the tests that need no
device, such as the tests that read the APK of the app. `ctest --preset android-device` runs every
test. It runs each test program with `androidtestrunner`, on the emulator or the device that `adb`
reaches. Start the emulator first, for example with `emulator -avd <name> -no-window`.

## Checks

```sh
cmake --workflow --preset gate
```

The gate builds `build-gate/` with AddressSanitizer, UBSan and clang-tidy. Then it runs the tests,
clang-format, clazy, qmlformat and qmllint. The pre-push hook runs it, and then the workflow
`android` of the section "Android".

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
| OpenSSL 3 | installed: from Homebrew on macOS, from [android_openssl](https://github.com/KDAB/android_openssl) on Android | Apache-2.0 |
| [Phosphor icons](https://github.com/phosphor-icons/core) | `external/qtuilib/node_modules/@phosphor-icons/core`, which `npm ci` installs | MIT. The app ships the license as `icons/LICENSE` of its resources |
| [Agent skills of Qt](https://github.com/TheQtCompanyRnD/agent-skills) | `.claude/skills`, `.claude/agents` | BSD-3-Clause |

The six libraries in `external/` are git submodules. QtUiLib and StorageKit are pinned to a
commit, and the other four to a release tag: libgit2 `v1.9.7`, libssh2 `libssh2-1.11.1`, md4c
`v0.6.0` and QtKeychain `0.18.0`. The agent skills are a copy of four skills and two agents of
commit `6b14b70`. `git log -- .claude` lists the changes for this project.
