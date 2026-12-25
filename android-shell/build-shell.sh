#!/bin/bash
# M0  Qt Android
#
# ./build-shell.sh                  arm64-v8a  APK
# ABI=x86_64 ./build-shell.sh       x86_64MuMu
# ./build-shell.sh install          +
set -uo pipefail

# ASCII AGP  ASCII  D:\OBS
ROOT="/d/obsd"
ABI="${ABI:-arm64-v8a}"
API="${API:-29}"
ACT="${1:-build}"

SDK="/c/Users/bbpcs/AppData/Local/Android/Sdk"
QT="/d/Qt/6.9.3"
GRADLE_BIN="/c/Users/bbpcs/.gradle/wrapper/dists/gradle-8.14.5-bin/3w1tvbe412g1z3jsd16ketrw6/gradle-8.14.5/bin"
# Gradle 8.12/8.14  JDK 25class file major version 69  Temurin 17
JDK17="$ROOT/tools/jdk17"

SDK_W=$(cygpath -w "$SDK")
SDK_F=$(cygpath -m "$SDK")
JDK_W=$(cygpath -w "$JDK17")

case "$ABI" in
  arm64-v8a) QTARCH=android_arm64_v8a ;;
  x86_64)    QTARCH=android_x86_64 ;;
  *) echo "ABI: $ABI" >&2; exit 1 ;;
esac

[ -d "$QT/$QTARCH" ]        || { echo "FATAL:  Qt for Android$QT/$QTARCH" >&2; exit 1; }
[ -d "$SDK/ndk/30.0.16138531" ] || { echo "FATAL:  Windows  NDK 30" >&2; exit 1; }
[ -x "$JDK17/bin/java.exe" ] || { echo "FATAL:  JDK 17$JDK17" >&2; exit 1; }
[ -d "$GRADLE_BIN" ]        || { echo "FATAL:  Gradle$GRADLE_BIN" >&2; exit 1; }

export JAVA_HOME="$JDK_W"
export ANDROID_HOME="$SDK_W"
export ANDROID_SDK_ROOT="$SDK_W"
export PATH="$ROOT/tools/pyenv/Scripts:$JDK17/bin:$QT/mingw_64/bin:$GRADLE_BIN:$PATH"

QT_W=$(cygpath -w "$QT/$QTARCH")
HOST_W=$(cygpath -w "$QT/mingw_64")
NDK_W="$SDK_W\\ndk\\30.0.16138531"
NINJA_W=$(cygpath -w "$(command -v ninja)")

BUILD_DIR="$ROOT/android-shell/build-$ABI"

echo "===  ==="
echo "cmake : $(cmake --version | head -1)"
echo "ninja : $(ninja --version)  ($NINJA_W)"
echo "gradle: $(gradle --version 2>/dev/null | awk '/^Gradle /{print $2; exit}')"
echo "Qt    : $QT_W"
echo "NDK   : $NDK_W"
echo "ABI   : $ABI   API=$API"

echo
echo "=== configure ==="
cmake -S "$ROOT/android-shell" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$NDK_W\\build\\cmake\\android.toolchain.cmake" \
  -DANDROID_ABI="$ABI" \
  -DANDROID_PLATFORM="android-$API" \
  -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=Release \
  -DQt6_DIR="$QT_W\\lib\\cmake\\Qt6" \
  -DQT_HOST_PATH="$HOST_W" \
  -DCMAKE_PREFIX_PATH="$QT_W" \
  -DANDROID_SDK_ROOT="$SDK_F" \
  -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH \
  -DCMAKE_MAKE_PROGRAM="$NINJA_W" || { echo "FATAL: configure"; exit 1; }

echo
echo "=== build apk ==="
cmake --build "$BUILD_DIR" --target apk -j"${NUMBER_OF_PROCESSORS:-8}" || { echo "FATAL: apk"; exit 1; }

APK=$(find "$BUILD_DIR" -path "*build/outputs/apk/*.apk" 2>/dev/null | head -1)
[ -n "$APK" ] || APK=$(find "$BUILD_DIR" -name "*.apk" 2>/dev/null | head -1)
[ -n "$APK" ] || { echo "FATAL:  APK"; exit 1; }

APKSIGNER="$SDK/build-tools/36.0.0/apksigner.bat"
[ -f "$APKSIGNER" ] || APKSIGNER="$SDK/build-tools/34.0.0/apksigner.bat"

# Release  androiddeployqt    debug.keystore
if ! "$APKSIGNER" verify "$APK" >/dev/null 2>&1; then
  echo
  echo "===  $(basename"$APK") ==="
  SIGNED="$(dirname "$APK")/$(basename "${APK%.apk}")-signed.apk"
  cp -f "$APK" "$SIGNED"
  "$APKSIGNER" sign \
    --ks "$(cygpath -w "$ROOT/android-shell/debug.keystore")" \
    --ks-key-alias androiddebugkey --ks-pass pass:android --key-pass pass:android \
    --out "$SIGNED" "$SIGNED" || { echo "FATAL: apksigner"; exit 1; }
  "$APKSIGNER" verify "$SIGNED" || { echo "FATAL:"; exit 1; }
  APK="$SIGNED"
fi

echo
echo "=== APK ==="
ls -la "$APK"

if [ "$ACT" = "install" ]; then
  ADB="$SDK/platform-tools/adb.exe"
  DEV="${DEV:-emulator-5554}"
  AAPT2="$SDK/build-tools/36.0.0/aapt2.exe"
  [ -f "$AAPT2" ] || AAPT2="$SDK/build-tools/34.0.0/aapt2.exe"
  PKG=$("$AAPT2" dump badging "$APK" 2>/dev/null | awk -F"'" '/^package:/{print $2; exit}')
  [ -n "$PKG" ] || PKG=org.qtproject.example.obs_shell
  echo
  echo "===  $PKG -> $DEV ==="
  "$ADB" -s "$DEV" install -r "$APK" || exit 1
  "$ADB" -s "$DEV" shell monkey -p "$PKG" -c android.intent.category.LAUNCHER 1 || exit 1
  echo "adb -s $DEV logcat -s QtApplication org.qtproject"
fi
