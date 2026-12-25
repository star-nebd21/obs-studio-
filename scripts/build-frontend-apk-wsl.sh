#!/bin/bash
# Build the Android frontend APK on Linux/WSL for arm64-v8a.
#
# Usage:
#   bash scripts/build-frontend-apk-wsl.sh           Build, sign, and verify the APK
#   bash scripts/build-frontend-apk-wsl.sh configure Configure only
#
# Toolchain paths may be provided by environment variables or
# ~/.obs-android-env.sh.
set -uo pipefail

ACT="${1:-build}"
API="${API:-29}"
ABI=arm64-v8a
ROOT="${OBS_REPO_ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"

[ -f "$HOME/.obs-android-env.sh" ] && . "$HOME/.obs-android-env.sh"

ROOT="${OBS_REPO_ROOT:-$ROOT}"
SDK="${ANDROID_SDK_ROOT:?ANDROID_SDK_ROOT is required}"
QT="${QT_DIR:?QT_DIR is required}"
HOST="${QT_HOST_PATH:?QT_HOST_PATH is required}"
NDK="${NDK_ROOT:?NDK_ROOT is required}"
GRADLE_BIN="${GRADLE_BIN:-}"
if [ -z "$GRADLE_BIN" ]; then
  if command -v gradle >/dev/null 2>&1; then
    GRADLE_BIN="$(dirname "$(command -v gradle)")"
  else
    GRADLE_BIN="$HOME/toolchain/gradle-8.14.5/bin"
  fi
fi

export PATH="$HOME/.venv/bin:$GRADLE_BIN:$SDK/platform-tools:$PATH"
export JAVA_HOME="${JAVA_HOME:-/usr/lib/jvm/java-17-openjdk-amd64}"

[ -d "$QT/android_arm64_v8a" ] || { echo "FATAL: Missing Qt for Android: $QT/android_arm64_v8a" >&2; exit 1; }
[ -d "$NDK" ] || { echo "FATAL: Missing Android NDK: $NDK" >&2; exit 1; }
[ -x "$JAVA_HOME/bin/java" ] || { echo "FATAL: Missing JDK 17: $JAVA_HOME" >&2; exit 1; }
[ -x "$GRADLE_BIN/gradle" ] || { echo "FATAL: Missing Gradle: $GRADLE_BIN" >&2; exit 1; }
command -v cmake >/dev/null || { echo "FATAL: cmake is not on PATH" >&2; exit 1; }

BUILD_DIR="$ROOT/build-fe-$ABI-plugins"
LOGDIR="$ROOT/.qoder"
mkdir -p "$LOGDIR"
LOG="${LOG:-$LOGDIR/fe-$ABI-apk-build-wsl.log}"

# Clear a Windows-generated cache before configuring in Linux.
if [ -f "$BUILD_DIR/CMakeCache.txt" ] && grep -aq 'Windows\\\|C:/\|D:/' "$BUILD_DIR/CMakeCache.txt" 2>/dev/null; then
  echo "=== Removing a Windows-generated CMake cache ==="
  rm -rf "$BUILD_DIR"
fi

echo "########## Android APK build $(date '+%F %T') ##########"
echo "cmake : $(cmake --version | head -1)"
echo "ninja : $(ninja --version)"
echo "gradle: $(gradle --version 2>/dev/null | awk '/^Gradle /{print $2; exit}')"
echo "Qt    : $QT/android_arm64_v8a  host=$HOST"
echo "NDK   : $NDK"
echo "ABI   : $ABI  API=$API  build=$BUILD_DIR"

# ---- configure ----
cmake -S "$ROOT/obs-studio" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI="$ABI" \
  -DANDROID_PLATFORM="android-$API" \
  -DANDROID_STL=c++_shared \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_PREFIX_PATH="$ROOT/deps-android/prebuilt/$ABI;$QT/android_arm64_v8a" \
  -DQT_HOST_PATH="$HOST" \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DENABLE_PLUGINS=ON \
  -DENABLE_FRONTEND=ON \
  -DENABLE_SCRIPTING=OFF \
  -DENABLE_HEVC=ON \
  -DANDROID_SDK_ROOT="$SDK" \
  -DCMAKE_INSTALL_PREFIX="$BUILD_DIR/install" 2>&1 | tee "$LOGDIR/fe-$ABI-apk-configure-wsl.log" | tail -25
CFG=${PIPESTATUS[0]}
echo "=== configure exit=$CFG ==="
[ "$CFG" = 0 ] || exit 1
[ "$ACT" = "configure" ] && { echo "=== Configure-only run complete ==="; exit 0; }

# ---- Build all targets ----
echo "=== Building all targets (log: $LOG) ==="
cmake --build "$BUILD_DIR" -j"$(nproc)" -- -k 0 > "$LOG" 2>&1
BUILD_RC=$?
echo "=== Build exit=$BUILD_RC  failed tasks=$(grep -c '^FAILED:' "$LOG") ==="
grep -E "error:|fatal error|FAILED:" "$LOG" | head -30
[ "$BUILD_RC" = 0 ] || { echo "FATAL: Build failed; see $LOG"; exit 1; }

# ---- Stage plugins for APK packaging ----
PKG_LIBS="$ROOT/obs-studio/frontend/cmake/android/libs/$ABI"
PLUG_SRC=$(find "$BUILD_DIR/rundir" -type d -path '*/lib/obs-plugins' 2>/dev/null | head -1)
if [ -n "$PLUG_SRC" ]; then
  mkdir -p "$PKG_LIBS"
  cp -f "$PLUG_SRC"/*.so "$PKG_LIBS"/
  echo "=== Staged plugins in frontend/cmake/android/libs/$ABI/: $(ls "$PKG_LIBS" | tr '\n' ' ') ==="
else
  echo "WARNING: No obs-plugins directory found in rundir; the APK may not contain OBS plugins"
fi

# ---- Force Qt/Gradle to package fresh plugin libraries ----
AB_DIR="$BUILD_DIR/frontend/android-build"
if [ -d "$AB_DIR" ]; then
  mkdir -p "$AB_DIR/libs/$ABI"
  [ -n "$PLUG_SRC" ] && cp -f "$PLUG_SRC"/*.so "$AB_DIR/libs/$ABI"/
  rm -f "$AB_DIR/obs-studio.apk"
  rm -rf "$AB_DIR/build/outputs/apk" \
         "$AB_DIR/build/intermediates/merged_jni_libs" \
         "$AB_DIR/build/intermediates/merged_native_libs" \
         "$AB_DIR/build/intermediates/stripped_native_libs"
  find "$AB_DIR/build/outputs" -name '*-signed*.apk' -delete 2>/dev/null
  echo "=== Forced repackaging with staged plugins in android-build/libs/$ABI ==="
fi

APP_LIB="$BUILD_DIR/frontend/libobs_${ABI}.so"
echo "=== Application library: $APP_LIB ==="
ls -la "$APP_LIB" 2>/dev/null || ls -la "$BUILD_DIR/frontend"/*.so 2>/dev/null

# ---- Package the APK with androiddeployqt ----
DEPLOY_QT="$HOST/bin/androiddeployqt"
FE="$BUILD_DIR/frontend"
echo "=== Running androiddeployqt (log: $LOGDIR/fe-$ABI-apk-wsl.log) ==="
( cd "$FE" && "$DEPLOY_QT" \
    --input "$FE/android-obs-studio-deployment-settings.json" \
    --output "$FE/android-build" \
    --apk "$FE/android-build/obs-studio.apk" \
    --depfile "$FE/android-build/obs-studio.d" \
    --builddir "$FE" --release ) > "$LOGDIR/fe-$ABI-apk-wsl.log" 2>&1
APK_RC=$?
echo "=== androiddeployqt exit=$APK_RC ==="
grep -iE "BUILD FAILED|FAILURE|CANNOT LINK|Exception|error:" "$LOGDIR/fe-$ABI-apk-wsl.log" | head -25
grep -iE "BUILD SUCCESSFUL|Android package built successfully" "$LOGDIR/fe-$ABI-apk-wsl.log" | tail -3
[ "$APK_RC" = 0 ] || { echo "FATAL: androiddeployqt failed; see $LOGDIR/fe-$ABI-apk-wsl.log"; exit 1; }

# ---- Verify the application entry point ----
RE="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf"
if [ -f "$APP_LIB" ]; then
  echo "=== Application main dynamic symbol ==="
  "$RE" --dyn-syms "$APP_LIB" | grep -w "main" || echo "FAIL: main not found in .dynsym"
fi

# ---- Sign the APK if needed ----
APK=$(find "$BUILD_DIR" -path "*build/outputs/apk/release/*-unsigned.apk" 2>/dev/null | head -1)
[ -n "$APK" ] || APK=$(find "$BUILD_DIR" -path "*build/outputs/apk/*.apk" ! -name '*-signed*.apk' 2>/dev/null | head -1)
[ -n "$APK" ] || { echo "FATAL: No APK was generated"; exit 1; }

APKSIGNER="$SDK/build-tools/36.0.0/apksigner"
[ -f "$APKSIGNER" ] || APKSIGNER="$SDK/build-tools/34.0.0/apksigner"
if ! "$APKSIGNER" verify "$APK" >/dev/null 2>&1; then
  echo "=== Signing $(basename "$APK") ==="
  SIGNED="$(dirname "$APK")/$(basename "${APK%.apk}")-signed.apk"
  cp -f "$APK" "$SIGNED"
  "$APKSIGNER" sign \
    --ks "$ROOT/android-shell/debug.keystore" \
    --ks-key-alias androiddebugkey --ks-pass pass:android --key-pass pass:android \
    --out "$SIGNED" "$SIGNED" || { echo "FATAL: apksigner signing failed"; exit 1; }
  "$APKSIGNER" verify "$SIGNED" || { echo "FATAL: APK signature verification failed"; exit 1; }
  APK="$SIGNED"
fi

echo "=== APK ==="
ls -la "$APK"
echo "=== Native libraries in APK ($ABI) ==="
unzip -l "$APK" | grep -c "lib/$ABI/" | xargs echo "lib/$ABI ="
AAPT2="$SDK/build-tools/36.0.0/aapt2"
[ -f "$AAPT2" ] || AAPT2="$SDK/build-tools/34.0.0/aapt2"
"$AAPT2" dump badging "$APK" 2>/dev/null | grep -E "^package:|application-label:|native-code"

# ---- Archive the generated APK ----
REL="$ROOT/releases"
mkdir -p "$REL"
STAMP=$(date '+%m%d-%H%M')
cp -f "$APK" "$REL/OBS-Android-$ABI-wsl-$STAMP.apk"
echo "=== Archived: $REL/OBS-Android-$ABI-wsl-$STAMP.apk ==="
md5sum "$APK" "$REL/OBS-Android-$ABI-wsl-$STAMP.apk"
echo "########## Complete $(date '+%F %T') ##########"
