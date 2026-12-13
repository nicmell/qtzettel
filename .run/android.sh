#!/bin/sh
# Builds the APK of the app, installs it on the device or emulator that adb
# reaches, starts it, and prints the log of the app until it is stopped.
set -eu

# The values of this machine. The run configuration "QtZettel Android" sets
# the same ones.
: "${QT_ROOT_DIR:=/opt/qt/6.12.0/macos}"
: "${ANDROID_HOME:=$HOME/Library/Android/sdk}"
: "${JAVA_HOME:=/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home}"
export QT_ROOT_DIR ANDROID_HOME JAVA_HOME
PATH=/opt/homebrew/bin:$PATH
avd=${QTZETTEL_AVD:-Pixel_8a}
package=org.qtproject.example.QtZettel
adb=$ANDROID_HOME/platform-tools/adb

cd "$(dirname "$0")/.."
if [ ! -f build-android/CMakeCache.txt ]; then
  cmake --preset android
fi
cmake --build --preset android --target QtZettel_make_apk

if ! "$adb" get-state >/dev/null 2>&1; then
  echo "No device: starting the emulator $avd"
  "$ANDROID_HOME/emulator/emulator" -avd "$avd" >/dev/null 2>&1 &
  "$adb" wait-for-device
  until [ "$("$adb" shell getprop sys.boot_completed | tr -d '\r')" = 1 ]; do
    sleep 2
  done
fi

"$adb" install -r build-android/src/app/android-build-QtZettel/QtZettel.apk
"$adb" shell am force-stop "$package"
"$adb" shell am start -n "$package/org.qtproject.qt.android.bindings.QtActivity"

pid=
until [ -n "$pid" ]; do
  sleep 1
  pid=$("$adb" shell pidof "$package" | tr -d '\r')
done
exec "$adb" logcat --pid="$pid"
