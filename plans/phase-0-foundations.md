# Phase 0: foundations

## Goal

After this phase, the project builds with four new libraries and has the target `qtzettel_core`.
The window shows an adaptive shell with empty panes. These are steps 1 and 2 of the version 1
plan.

## Before you start

- Decisions that apply: D3, D10, D12, D13, D16 and D19. See `README.md` in this folder.
- Homebrew has OpenSSL 3 on this machine, at `/opt/homebrew/opt/openssl@3`. On 2026-12-11 it was
  version 3.6.3.
- The Qt install at `/opt/qt/6.12.0/macos` has Qt Sql, Qt Concurrent and Qt Network.
- libgit2 has some hundreds of C files. Before the first build, look at the memory rules of the
  global instructions.

## The build today

| Fact | Where |
|---|---|
| The project enables C++ only: `LANGUAGES CXX` | `CMakeLists.txt:3` |
| Qt components: Core, Gui, Widgets, Qml, Quick, QuickControls2, Svg, Test | `CMakeLists.txt:9-10` |
| The submodules are added inside `block()`, with `CMAKE_COMPILE_WARNING_AS_ERROR OFF` and `SYSTEM` | `CMakeLists.txt:23-27` |
| `CMAKE_CXX_CLANG_TIDY` is set after the block, so clang-tidy skips the submodules | `CMakeLists.txt:29-31` |
| The gate preset puts the sanitizer flags in `CMAKE_CXX_FLAGS` only. C code gets none | `CMakePresets.json:45-46` |
| `qtzettel_checks` adds the strict Qt macros, `-Weverything` for each source, and the lint tests | `cmake/QtZettelChecks.cmake:46-66` |
| The test `tst_app` runs with `QT_QPA_PLATFORM=offscreen` | `tests/CMakeLists.txt:10-12` |
| `qtzettel_ui` is a static library with the QML module `QtZettel` and one file, `Main.qml` | `src/app/CMakeLists.txt:1-7` |
| `Main.qml` is a window of 640 by 480 with one label | `src/app/Main.qml` |

## Step 1: build and dependencies

Branch: `dependencies`.

### Submodules

| Library | URL | Tag | Folder |
|---|---|---|---|
| libgit2 | `https://github.com/libgit2/libgit2` | `v1.9.7` | `external/libgit2` |
| libssh2 | `https://github.com/libssh2/libssh2` | `libssh2-1.11.1` | `external/libssh2` |
| md4c | `https://github.com/mity/md4c` | `v0.6.0` | `external/md4c` |
| QtKeychain | `https://github.com/frankosterfeld/qtkeychain` | `0.18.0` | `external/qtkeychain` |

For each library, add the submodule, check out the tag inside it, and stage the folder.

### Changes to CMake

1. In `project()`, enable both languages: `LANGUAGES C CXX`.
2. Add `Sql`, `Concurrent` and `Network` to the Qt components.
3. Before the block, call `find_package(OpenSSL 3 REQUIRED)`.
4. In the hidden preset `base`, add the cache variable `OPENSSL_ROOT_DIR` with the value
   `/opt/homebrew/opt/openssl@3`.
5. At the start of the block, set `CMAKE_POLICY_DEFAULT_CMP0077` and
   `CMAKE_POLICY_DEFAULT_CMP0126` to `NEW`. Set `BUILD_SHARED_LIBS` and `BUILD_TESTING` to `OFF`.
6. Add the four folders in this order: md4c, libssh2, libgit2, QtKeychain. Use `SYSTEM` and
   `EXCLUDE_FROM_ALL`. Set the variables of the table below before each one.
7. After the block, add one interface target for libgit2. It links `libgit2package`, and it adds
   `external/libgit2/include` as a system include folder.
8. Add `src/core/CMakeLists.txt` with the static library `qtzettel_core`. Call
   `qtzettel_checks(qtzettel_core)`. Add the folder before `src/app`.

| Library | Variables |
|---|---|
| md4c | `BUILD_MD2HTML_EXECUTABLE OFF`, `BUILD_HTML_LIBRARY OFF` |
| libssh2 | `BUILD_EXAMPLES OFF`, `BUILD_STATIC_LIBS ON`, `CRYPTO_BACKEND OpenSSL`, `ENABLE_ZLIB_COMPRESSION OFF` |
| libgit2 | `BUILD_TESTS OFF`, `BUILD_CLI OFF`, `BUILD_EXAMPLES OFF`, `USE_HTTPS SecureTransport`, `USE_SSH libssh2`, `USE_BUNDLED_ZLIB ON`, `REGEX_BACKEND builtin`, `USE_NTLMCLIENT OFF`, `USE_GSSAPI OFF` |
| libgit2, to find libssh2 | `LIBSSH2_INCLUDE_DIR` is `external/libssh2/include`. `LIBSSH2_LIBRARY` is the target `libssh2_static`. `HAVE_LIBSSH2_MEMORY_CREDENTIALS` is `1` in the cache |
| QtKeychain | `BUILD_TRANSLATIONS OFF`, `BUILD_TEST_APPLICATION OFF`, `BUILD_QTQUICK_DEMO OFF` |

`qtzettel_core` links `Qt6::Core`, `Qt6::Sql`, `Qt6::Concurrent`, `Qt6::Network`,
`StorageKit::StorageKit`, the libgit2 interface target, `md4c`, `qt6keychain` and
`OpenSSL::Crypto`.

A static library needs one source. The first one is `src/core/gitlibrary.h` and `.cpp`: a type
that calls `git_libgit2_init()` in its constructor and `git_libgit2_shutdown()` in its destructor.
`main.cpp` creates one before the QML engine.

### Traps

Each trap comes from the sources of the library at its tag.

1. libgit2 asks for CMake 3.5.1 and libssh2 for 3.7. With those versions, `option()` and
   `set(... CACHE ...)` replace a normal variable of the same name. The two policy defaults of
   change 5 stop that. After the configure, read the values with `cmake -LA build`.
2. libgit2 looks for libssh2 at configure time, first with `pkg-config` and then with
   `find_library`. The submodule has no library file at that time. The variables of the table
   give libgit2 the answer.
3. If the machine has a `libssh2.pc` file, `pkg-config` finds it first and libgit2 links that
   library. Read the link line of a test program. It must name the libssh2 of `external/`.
4. libgit2 tests for `libssh2_userauth_publickey_frommemory` with a link test, which fails
   against a target that is not built. Then libgit2 has no support for keys from memory. QtZettel
   keeps keys in the keychain, so it needs that support. The cache variable gives the answer.
5. `libgit2package` gives no include folder to a target that links it from the build tree. That
   is why change 7 exists.
6. `BUILD_TRANSLATIONS` of QtKeychain is `ON` by default and needs Qt LinguistTools.
7. libssh2 uses `BUILD_TESTING` for its own tests. md4c adds a folder for its command-line tool.
   After the configure, list the targets. Make sure that no example, tool or test of a library
   builds.
8. The gate does not put sanitizer flags on C code. Leave it so.

### Tests

The subject of these tests is the build configuration of this project.

File: `tests/tst_libraries.cpp`.

| Test | Bug that it catches |
|---|---|
| `libgit2HasHttpsAndSsh` | The build has no HTTPS or no SSH transport, and a clone fails only at run time |
| `libgit2AcceptsAnSshKeyFromMemory` | libgit2 has no support for keys from memory, and a key from the keychain fails only at run time |
| `md4cReportsHighlightSpans` | The md4c tag has no highlight extension, and `==text==` stays plain text |

Notes:

- `git_libgit2_features()` returns the transports.
- `git_credential_ssh_key_memory_new()` returns an error in a build with no memory support. The
  test needs a private key in the test file. Generate one for the test only.
- For md4c, parse `==x==` with `MD_FLAG_HIGHLIGHT` and count the `MD_SPAN_MARK` spans.

### Documents

- `README.md`: add the four libraries and OpenSSL to the table "Dependencies". Add OpenSSL 3 from
  Homebrew to the section "Build".
- `CLAUDE.md`: add `src/core/` and the new submodules to the section "Layout".

### Done

- `cmake --workflow --preset gate` passes.
- The values of the table show in `cmake -LA build-gate`.
- The wall time and the maximum RSS of the first full build are in the project memory.

## Step 2: adaptive shell

Branch: `shell`.

### What QtUiLib gives

QtUiLib exports no adaptive helper. Its gallery builds the pattern from exported parts:

- `examples/gallery/Main.qml:21` has `readonly property bool wide: width >= 900`.
- At 900 px and more, a `Rectangle` of 232 px is the side column. Under 900 px, the same list is
  inside a `Drawer`, and a menu button opens it.
- `onWideChanged` closes the drawer on the change to wide.
- `Drawer` is 378 px wide, and at most 85 percent of the window.
- Colors come from `Theme.maps`: `import QtUiLib.Theme`, then
  `readonly property MapTokens maps: Theme.maps as MapTokens`.

`SplitView` and `StackView` keep the look of the Basic style in QtUiLib.

### Design

`Main.qml` stays the root. It is an `ApplicationWindow` with a minimum size of 320 by 480 and a
start size of 1100 by 720.

| Property of the window | Value |
|---|---|
| `compact` | `width < 600` |
| `expanded` | `width >= 900` |
| `rightPanelFixed` | `width >= 1200` |

The state of the shell lives in one object, apart from the layout. It has the path of the open
note, which is empty for no note, and two flags for the sidebar drawer and the right panel. Each
layout reads the same object. A change of the width class changes the layout and keeps the state.

New QML files in the module `QtZettel`, each one a placeholder with a label for now:

| File | Object name | Role |
|---|---|---|
| `Sidebar.qml` | `sidebar` | Content of the left column and of the left drawer |
| `NotesListPane.qml` | `notesList` | The notes list |
| `NotePane.qml` | `notePane` | The open note |
| `RightPanel.qml` | `rightPanel` | Content of the right column and of the right drawer |

Layout rules:

- Compact: the list fills the window. With an open note, the note fills the window and a back
  button closes it.
- 600 px and more: a list column of 320 px, and the note in the rest.
- Expanded: a sidebar column of 232 px before the list column.
- Under 900 px: the sidebar is in a `Drawer` on the left edge. The menu button, with the object
  name `menuButton`, opens it.
- Right panel: a column of 280 px from 1200 px, and a `Drawer` on the right edge under 1200 px.

Use fixed columns, not `SplitView`.

At the window, set `Theme.componentSize` to `ControlSize.Touch` on Android only.

In `main.cpp`, set the application name to `QtZettel` before the engine starts. The data folder
of later phases takes its name from it.

### Tests

File: `tests/tst_app.cpp`. Set the size before the load with `engine.setInitialProperties()`, as
`tst_gallery.cpp:87` of QtUiLib does. Find the panes by object name.

| Test | Bug that it catches |
|---|---|
| `noteStaysOpenWhenTheWindowGetsNarrow` | At 1280 px a note is open. After a resize to 390 px, the list shows and the note is closed |
| `sidebarIsADrawerUnder900` | At 390 px the sidebar is a fixed column and covers the list |
| `menuButtonOpensTheSidebar` | At 390 px no control opens the sidebar |
| `rightPanelIsAColumnFrom1200` | At 1280 px the right panel opens as a drawer over the note |

The two tests that exist stay: the window loads with no warning, and StorageKit imports.

### Done

- The four tests pass, and `qmllint` reports nothing for the new files.
- The app starts and shows the four placeholders at 1280 px, 800 px and 390 px.

## Out of scope

- Content of the panes. Phase 3 fills the sidebar and the list.
- Icons. Phase 3 adds the Phosphor icons through QtUiLib. The menu button has text for now.

## Report back

- The final text of the block in `CMakeLists.txt`, and each variable that did not take its value.
- The link line that proves which libssh2 the build uses.
- The wall time and the maximum RSS of the first build of the gate.
- The object names and the properties of the shell that phase 3 builds on.
