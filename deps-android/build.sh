#!/bin/bash
# Android  WSL2 Ubuntu
#
# ./build.sh --list
# ./build.sh arm64-v8a
# ./build.sh arm64-v8a core
# ./build.sh arm64-v8a jansson ffmpeg
# ./build.sh arm64-v8a core --clean
#
# <>/prebuilt/<abi>/{include,lib,...}
set -uo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
source "$HERE/versions.sh"
source "$HERE/defs.sh"

NDK="${NDK:-$HOME/ndk/30.0.16138531}"
API="${API:-29}"
JOBS="${JOBS:-$(nproc)}"
WORK="${WORK:-$HOME/deps-work}"
HOST_TAG=linux-x86_64
BUILD_TRIPLE="$(uname -m)-unknown-linux-gnu"

export NDK API JOBS BUILD_TRIPLE

usage() { sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }

case "${1:-}" in
  ""|--list)
    if [ "${1:-}" = "--list" ]; then
      echo "NDK=$NDK  API=$API  JOBS=$JOBS"
      for b in $DEP_BATCHES; do
        echo "[ $b]"
        for d in $(batch_deps "$b"); do
          printf '   %-10s %-10s\n' "$d" "$(dep_version "$d")"
        done
      done
      exit 0
    fi
    usage ;;
esac

ABI=$1; shift
case "$ABI" in
  arm64-v8a) TRIPLE=aarch64-linux-android; ARCH_EXPECT='AArch64' ;;
  x86_64)    TRIPLE=x86_64-linux-android;  ARCH_EXPECT='Advanced Micro Devices X86-64' ;;
  armeabi-v7a) TRIPLE=arm-linux-androideabi; ARCH_EXPECT='ARM' ;;
  *) echo "ABI: $ABI (arm64-v8a | x86_64)" >&2; exit 1 ;;
esac

TOOLCHAIN="$NDK/toolchains/llvm/prebuilt/$HOST_TAG"
SYSROOT="$TOOLCHAIN/sysroot"
[ -d "$SYSROOT" ] || { echo "FATAL: NDK sysroot $SYSROOT" >&2; exit 1; }

export ABI TRIPLE TOOLCHAIN SYSROOT
export CC="$TOOLCHAIN/bin/${TRIPLE}${API}-clang"
export CXX="$TOOLCHAIN/bin/${TRIPLE}${API}-clang++"
export AR="$TOOLCHAIN/bin/llvm-ar"
export AS=$CC
export RANLIB="$TOOLCHAIN/bin/llvm-ranlib"
export STRIP="$TOOLCHAIN/bin/llvm-strip"
export NM="$TOOLCHAIN/bin/llvm-nm"
export OBJCOPY="$TOOLCHAIN/bin/llvm-objcopy"
export OBJDUMP="$TOOLCHAIN/bin/llvm-objdump"
export LD="$TOOLCHAIN/bin/ld.lld"
# NDK 30  ${TRIPLE}-stringsx264  endian test  strings
export STRINGS="$TOOLCHAIN/bin/llvm-strings"

PREFIX="$WORK/prefix/$ABI"
STATE="$WORK/state/$ABI"
EXPORT="$HERE/prebuilt/$ABI"
mkdir -p "$PREFIX" "$STATE" "$WORK/src" "$EXPORT"
export PREFIX


CLEAN=0
TARGETS=""
for a in "$@"; do
  case "$a" in
    --clean) CLEAN=1 ;;
    *) if echo " $DEP_BATCHES " | grep -q " $a "; then
         TARGETS="$TARGETS $(batch_deps "$a")"
       else TARGETS="$TARGETS $a"; fi ;;
  esac
done
[ -z "${TARGETS// /}" ] && for b in $DEP_BATCHES; do TARGETS="$TARGETS $(batch_deps "$b")"; done

src_dir() { echo "$WORK/src/$ABI/$1"; }

_extract() {
  local dep=$1
  local fn
  fn=$(ls "$HERE"/src/${dep}-*-* 2>/dev/null | head -1)
  [ -n "$fn" ] || { echo "! src/$dep-* fetch.sh"; return 1; }
  local d="$WORK/src/$ABI/$dep"
  if [ -d "$d" ] && [ -n "$(ls -A "$d" 2>/dev/null)" ]; then
    return 0
  fi
  echo "$(basename"$fn")"
  rm -rf "$d"; mkdir -p "$d"
  tar -xf "$fn" -C "$d" --strip-components=1 || { echo "!"; return 1; }
}

export_to_windows() {
  echo "->  $EXPORT"
  mkdir -p "$EXPORT"
  ( cd "$PREFIX" && tar -cf - . ) | ( cd "$EXPORT" && tar -xf - ) \
    || echo "! Windows  prebuilt"
  _relocate_cmake_package "$EXPORT"
}

# $PREFIXLinux CMake  *Targets.cmake
# libCURL  INTERFACE_LINK_LIBRARIES
# /home/bbpcs/deps-work/prefix/<abi>/lib/libmbedtls.aWSL  configure
# Windows  configure  ninja  missing and no known rule to make it
# *Targets.cmake  _IMPORT_PREFIX

_relocate_cmake_package() {
  local root="$1" n
  [ -d "$root/lib/cmake" ] || return 0
  n=$(grep -rl -- "$PREFIX" "$root/lib/cmake" "$root/share/cmake" 2>/dev/null | wc -l)
  [ "$n" = 0 ] && return 0
  grep -rl -- "$PREFIX" "$root/lib/cmake" "$root/share/cmake" 2>/dev/null |
    while read -r f; do
      sed -i "s|$PREFIX|\${_IMPORT_PREFIX}|g" "$f"
      echo "~  $f"
    done
}

# ABI  .o
# $PREFIX
_audit_arch() {
  local f m bad=0
  for f in "$PREFIX"/lib/*.a "$PREFIX"/lib/*/*.a; do
    [ -f "$f" ] || continue
    m=$(readelf -h "$f" 2>/dev/null |
        sed -n 's/^[[:space:]]*Machine:[[:space:]]*\(.*\)[[:space:]]*$/\1/p' | sort -u)
    if [ "$m" != "$ARCH_EXPECT" ]; then
      echo "! $(basename"$f") => [$m]"
      bad=1
    fi
  done
  return $bad
}

FAILED=""
BUILT=0
for dep in $TARGETS; do
  fn="build_$(echo "$dep" | tr '-' '_')"
  if ! declare -f "$fn" >/dev/null; then
    echo "[$dep]  $fn"; FAILED="$FAILED $dep"; continue
  fi
  stamp="$STATE/$dep.done"
  if [ "$CLEAN" = 0 ] && [ -f "$stamp" ]; then
    echo "[$dep] --clean"
    continue
  fi
  echo "==================================================="
  echo "[$dep $(dep_version "$dep")] ABI=$ABI"
  _extract "$dep" || { FAILED="$FAILED $dep"; continue; }
  start=$(date +%s)
  if ( set -e; "$fn" ); then
    if ! _audit_arch; then
      echo "[$dep] $ABI  --clean"
      FAILED="$FAILED $dep"
      continue
    fi
    dur=$(( $(date +%s) - start ))
    touch "$stamp"
    echo "[$dep] ${dur}s"
    BUILT=$((BUILT+1))
    export_to_windows
  else
    echo "[$dep]"
    FAILED="$FAILED $dep"
  fi
done

echo "==================================================="
echo "$BUILT :${FAILED:- }"
[ -n "$FAILED" ] && exit 1
exit 0
