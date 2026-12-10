# QtZettel

A Qt Quick app.

## Build

QtZettel needs Qt 6.12.0 for macOS with its Qt Creator, CMake 3.28 or later, and Ninja.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The app is `build/src/app/QtZettel.app`. If Qt is not on the `PATH`, set `QT_ROOT_DIR` to it,
such as `/opt/qt/6.12.0/macos`.

## Checks

```sh
cmake --workflow --preset gate
```

The gate builds `build-gate/` with AddressSanitizer, UBSan and clang-tidy. Then it runs the tests,
clang-format, clazy, qmlformat and qmllint. The pre-push hook runs it.
