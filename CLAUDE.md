# QtZettel

A Qt Quick app for Qt 6.12, styled with QtUiLib, with StorageKit for the storage that the user grants. README.md covers the build.

## Build and test

- Clone with `--recurse-submodules`, or run `git submodule update --init` after a clone.
- `cmake --preset dev` configures `build/`, which clangd reads, and `cmake --build --preset dev` builds it. Configure before the first edit of a session: clangd keeps a wrong command for a file that it opened before `build/compile_commands.json` existed.
- `ctest --preset dev` runs the tests and the lints of each file.
- `cmake --workflow --preset gate` runs every check in `build-gate/`: ASan and UBSan, clang-tidy in the build, the tests, clang-format, clazy, qmlformat and qmllint. The pre-push hook runs it. The first configure of a clone sets `core.hooksPath` to `.githooks/`.
- The configure finds Qt 6.12.0 through `QT_ROOT_DIR`, or else through `PATH`. It takes clang-format, clang-tidy and clazy-standalone from the Qt Creator of that Qt install. If one of them is not from LLVM 22, the configure fails.

## Layout

- `src/app/`: `main.cpp`, the app `QtZettel`, and the static library `qtzettel_ui` with the QML module `QtZettel`, which the tests link. `main.cpp` creates a `QApplication`, because the pickers of StorageKit need one, and selects the QtUiLib style before the QML engine exists.
- `tests/`: `tst_app` loads the main window, and imports StorageKit at run time.
- `external/qtuilib` and `external/storagekit`: QtUiLib and StorageKit, as git submodules. They build with their own rules: without the strict macros of Qt, `-Weverything`, clang-tidy and `-Werror`. Their headers are system headers here.
- `cmake/QtZettelChecks.cmake`: `qtzettel_checks(<target>)` gives a target of the project the warnings, the strict macros of Qt and the lint tests of its files.
- `plans/`: one plan for each phase of version 1, and one for the changes to StorageKit. `plans/README.md` is the index.
- `.claude/skills/` and `.claude/agents/`: the skills `qt-cpp-review`, `qt-qml-review`, `qt-qml` and `qt-ui-design`, and the agents of the two reviews, copied unchanged from the agent skills of Qt. README.md names the commit.
- `.mcp.json`: the server `qmlpreview`, the live preview of QML. It is `QmlPreviewMcpServer` in the `bin` folder of Qt, and Claude Code finds it through `PATH`. The component "QML Live Preview for AI Agents" of the Qt installer installs it. It previews the app of `build/`, because only the `dev` preset defines `QT_QML_DEBUG`. `src/app/CMakeLists.txt` writes the resource map that the server reads to find the QML files of the app.

## Conventions

- Every target of the project calls `qtzettel_checks`.
- Every bug fix comes with a test that fails without it.
- A change to QtUiLib or StorageKit lands in its own repository first. Then the submodule here moves to the new commit.
- StorageKit writes its QML module outside `QT_QML_OUTPUT_DIRECTORY`. If a QML file of QtZettel imports StorageKit, `qt_add_qml_module` gets `IMPORT_PATH ${CMAKE_BINARY_DIR}/external/storagekit`: without it, qmllint fails the import. With it, qmllint still reports each call to a method of StorageKit as "can be shadowed" (`compiler`).
- The lint of `qt-qml-review` takes `--qmllint-args="-I build/qml -I build/external/storagekit"`, after a build of the `dev` preset: without it, qmllint fails the import of QtUiLib.
- `qt-cpp-review` runs without `analyse`: the gate runs clang-tidy and clazy with the configuration of the project, and `analyse` runs them with the configuration of the skill.
- The C++, Qt and QML references of the `project-setup` skill of nick-rules state the reason of each setting. The `clean-code` skill holds the design rules.
- Comments state facts that the code cannot. Rationale goes in README.md or this file.
