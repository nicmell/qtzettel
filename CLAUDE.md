# QtZettel

A Qt Quick app for Qt 6.12. README.md covers the build.

## Build and test

- `cmake --preset dev` configures `build/`, which clangd reads, and `cmake --build --preset dev` builds it. Configure before the first edit of a session: clangd keeps a wrong command for a file that it opened before `build/compile_commands.json` existed.
- `ctest --preset dev` runs the tests and the lints of each file.
- `cmake --workflow --preset gate` runs every check in `build-gate/`: ASan and UBSan, clang-tidy in the build, the tests, clang-format, clazy, qmlformat and qmllint. The pre-push hook runs it. The first configure of a clone sets `core.hooksPath` to `.githooks/`.
- The configure finds Qt 6.12.0 through `QT_ROOT_DIR`, or else through `PATH`. It takes clang-format, clang-tidy and clazy-standalone from the Qt Creator of that Qt install. If one of them is not from LLVM 22, the configure fails.

## Layout

- `src/app/`: `main.cpp`, the app `QtZettel`, and the static library `qtzettel_ui` with the QML module `QtZettel`, which the tests link.
- `tests/`: `tst_app` loads the main window.
- `cmake/QtZettelChecks.cmake`: `qtzettel_checks(<target>)` gives a target of the project the warnings, the strict macros of Qt and the lint tests of its files.

## Conventions

- Every target of the project calls `qtzettel_checks`.
- Every bug fix comes with a test that fails without it.
- The C++, Qt and QML references of the `project-setup` skill of nick-rules state the reason of each setting. The `clean-code` skill holds the design rules.
- Comments state facts that the code cannot. Rationale goes in README.md or this file.
