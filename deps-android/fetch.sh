#!/bin/bash
# deps-android/src/
# Windows Git Bash github  Windows
#
# ./fetch.sh
# ./fetch.sh core
# ./fetch.sh jansson ffmpeg
set -uo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
# shellcheck source=versions.sh
source "$HERE/versions.sh"

PROXY="${OBS_PROXY:-http://127.0.0.1:7892}"
SRC="$HERE/src"
mkdir -p "$SRC"


TARGETS=""
for a in "$@"; do
  if echo " $DEP_BATCHES " | grep -q " $a "; then
    TARGETS="$TARGETS $(batch_deps "$a")"
  else
    TARGETS="$TARGETS $a"
  fi
done
[ -z "${TARGETS// /}" ] && TARGETS=$(dep_names | tr '\n' ' ')

FAIL=""
SKIP=""
for d in $TARGETS; do
  url=$(dep_url "$d")
  if [ -z "$url" ]; then
    echo "[SKIP] $d :"
    SKIP="$SKIP $d"; continue
  fi
  ver=$(dep_version "$d")
  fn="$(basename "$url")"
  out="$SRC/${d}-${ver}-${fn}"
  if [ -s "$out" ]; then
    echo "[CACHE] $d ($ver)"
    continue
  fi
  prox=""
  case "$url" in
    *github.com*) prox="-x $PROXY" ;;
  esac
  echo "[GET ] $d $ver -> $fn"
  # shellcheck disable=SC2086
  if ! curl -fL --retry 3 --retry-delay 2 -C - -sS $prox -o "$out.part" "$url"; then
    echo "[FAIL] $d $url"
    rm -f "$out.part"; FAIL="$FAIL $d"; continue
  fi
  mv "$out.part" "$out"
  printf '       %8d bytes\n' "$(stat -c %s "$out")"
done

echo "=============================="
echo ":${FAIL:- }  :${SKIP:- }"
[ -n "$FAIL" ] && exit 1
exit 0
