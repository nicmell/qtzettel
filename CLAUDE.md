# QtZettel

A Qt Quick app for Qt 6.12, styled with QtUiLib, with StorageKit for the storage that the user grants. README.md covers the build.

## Build and test

- Clone with `--recurse-submodules`, or run `git submodule update --init` after a clone.
- Run `npm ci --omit=dev` in `external/qtuilib` one time in each checkout, before its first configure. The configure takes the Phosphor icons of the app from there, and stops without them.
- `cmake --preset dev` configures `build/`, which clangd reads, and `cmake --build --preset dev` builds it. Configure before the first edit of a session: clangd keeps a wrong command for a file that it opened before `build/compile_commands.json` existed.
- `ctest --preset dev` runs the tests and the lints of each file.
- To look at the window, run `QTZETTEL_SHOTS=<folder> build/tests/tst_screens saveShots`. It saves each screen and dialog of the app at 360×640 with the touch size in both schemes, at 800×600, and at 1280×800 in both schemes, as PNG files in that folder.
- `cmake --workflow --preset gate` runs every check in `build-gate/`: ASan and UBSan, clang-tidy in the build, the tests, clang-format, clazy, qmlformat and qmllint. The pre-push hook runs it. The first configure of a clone sets `core.hooksPath` to `.githooks/`.
- `cmake --workflow --preset android` configures `build-android/` for Android arm64-v8a, builds the APKs and runs the tests that need no device. The pre-push hook runs it after the gate. `ctest --preset android-device` runs every test on the emulator or device that `adb` reaches. README.md lists what the Android build needs.
- The configure finds Qt 6.12.0 through `QT_ROOT_DIR`, or else through `PATH`. It takes clang-format, clang-tidy and clazy-standalone from the Qt Creator of that Qt install. If one of them is not from LLVM 22, the configure fails.

## Layout

- `src/core/`: the static library `qtzettel_core`, C++ with no QML, which the tests and the app link. It links libgit2, QtKeychain and OpenSSL. `GitLibrary` keeps libgit2 initialized while it exists. `main.cpp` creates one before the `QApplication`. The destructor of the `QApplication` waits for the jobs of the global thread pool, so libgit2 outlives them.
- `src/formats/markdown/`: the static library `qtzettel_markdown` of the format Markdown, with no QML: the parser on md4c, the frontmatter, the metadata of a note, `MarkdownFormat`, the snippets and the text operations of the editor. `qtzettel_ui` links it.
- `src/app/`: `main.cpp`, the app `QtZettel`, and the static library `qtzettel_ui` with the QML module `QtZettel`, which the tests link. The module holds the QML files, `Workspace`, the models and `AppConfiguration`. `Workspace` does all file and database work on one worker thread, in order. `main.cpp` creates a `QApplication`, because the pickers of StorageKit need one, and selects the QtUiLib style before the QML engine exists. It makes `Workspace`, `AppConfiguration`, `SyncController` and `GitHubController` and gives them to `Main.qml` as the required properties `workspace`, `configuration`, `sync` and `github`.
- `tests/`: one program `tst_<type>` for a type and the types that it uses, such as `tst_filestore`. These programs share `testhelpers.h`, and the programs of the types of `qtzettel_ui` share the data folder of `appdata.h`. `tst_app` loads the main window, and imports StorageKit at run time. `tst_screens` shows each screen at 360 px wide and checks it for warnings, for items wider than the window and for dialogs that are not sheets. Both load the window through `appwindow.h`. `bench_core` is not a test: it prints the measures of `README.md`, with the repository of `benchrepository.h`. `tst_libraries` checks the build of libgit2 and md4c: HTTPS, SSH, SSH keys from memory and highlight spans. On Android, `app-apk-has-openssl` and `app-apk-has-sqlite-driver` read the APK of the app.
- `external/`: the git submodules, QtUiLib and StorageKit at a commit, and libgit2, libssh2, md4c and QtKeychain at a release tag. One `block()` of `CMakeLists.txt` adds them. They build with their own rules: without the strict macros of Qt, `-Weverything`, clang-tidy and `-Werror`. Their headers are system headers here. The four libraries build only for a target that links them, and the target `git2` links libgit2 with its headers.
- `cmake/QtZettelChecks.cmake`: `qtzettel_checks(<target>)` gives a target of the project the warnings, the strict macros of Qt and the lint tests of its files. `qtzettel_add_test(<target>)` registers a test program. On Android it runs the APK of the program through `androidtestrunner`, with the label `device`.
- `cmake/QtZettelFormats.cmake`: `qtzettel_add_format(<name> [REQUIRED] SOURCES … LIBRARIES …)` makes the static library `qtzettel_<name>` of a format, with the option `QTZETTEL_FORMAT_<NAME>`. The configure stops if a format links another format or the shell, or if the core links md4c or a format.
- `plans/`: one plan for each phase of versions 1 and 2, and one for the changes to StorageKit. `plans/README.md` is the index. `plans/version-2-sessions.md` starts the lead of version 2. `plans/csv/csv-in-qtzettel.md` is the contract for CSV files.
- `TODO.md`: the progress of versions 1 and 2, with one checkbox for each phase and each step of `plans/`.
- `.claude/skills/` and `.claude/agents/`: the skills `qt-cpp-review`, `qt-qml-review`, `qt-qml` and `qt-ui-design`, and the agents of the two reviews, copied from the agent skills of Qt. The copies have changes for this project. README.md names the commit.
- `.mcp.json`: the server `qmlpreview`, the live preview of QML. It is `QmlPreviewMcpServer` in the `bin` folder of Qt, and Claude Code finds it through `PATH`. The component "QML Live Preview for AI Agents" of the Qt installer installs it. It previews the app of `build/`, because only the `dev` preset defines `QT_QML_DEBUG`. `src/app/CMakeLists.txt` writes the resource map that the server reads to find the QML files of the app.

## Conventions

- Every target of the project calls `qtzettel_checks`.
- Every test program registers through `qtzettel_add_test`. On Android, a plain `add_test` runs the library of the program on the host, and the workflow `android` fails.
- Every bug fix comes with a test that fails without it.
- A change to QtUiLib or StorageKit lands in its own repository first. Then the submodule here moves to the new commit.
- If version 1 needs a generic component for a base element of the design system, build it in QtUiLib. Follow the rules in the `CLAUDE.md` of that repository. QtZettel then uses the component through the submodule.
- qmllint reports a call to a method of a C++ type through a property as "can be shadowed" (`compiler`). A QML file calls methods only on the objects that it declares, by their id. It writes the `FINAL` properties of the objects that it gets.
- A touch tap reaches a `TapHandler` of any button. A `TapHandler` for the right button sets `acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad`. `tst_app::touchTapOpensNoMenu` covers the handlers of phase 4.
- StorageKit writes its QML module outside `QT_QML_OUTPUT_DIRECTORY`. If a QML file of QtZettel imports StorageKit, `qt_add_qml_module` gets `IMPORT_PATH ${CMAKE_BINARY_DIR}/external/storagekit`: without it, qmllint fails the import. With it, qmllint still reports each call to a method of StorageKit as "can be shadowed" (`compiler`).
- The C++, Qt and QML references of the `project-setup` skill of nick-rules state the reason of each setting. The `clean-code` skill holds the design rules.
- Comments state facts that the code cannot. Rationale goes in README.md or this file.
