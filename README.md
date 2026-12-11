# QtZettel

A Qt Quick app.

## Build

QtZettel needs Qt 6.12.0 for macOS with Qt Svg and its Qt Creator, CMake 3.28 or later, and
Ninja.

```sh
git clone --recurse-submodules git@github.com:nicmell/qtzettel.git
cd qtzettel
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The app is `build/src/app/QtZettel.app`. If Qt is not on the `PATH`, set `QT_ROOT_DIR` to it,
such as `/opt/qt/6.12.0/macos`.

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
| Qt 6.12 | installed | LGPL-3.0, GPL or commercial |
| [Agent skills of Qt](https://github.com/TheQtCompanyRnD/agent-skills) | `.claude/skills`, `.claude/agents` | BSD-3-Clause |

The two libraries are git submodules, each pinned to a commit. The agent skills are a copy of four
skills and two agents of commit `6b14b70`. `git log -- .claude` lists the changes for this project.
