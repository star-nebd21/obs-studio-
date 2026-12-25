#!/bin/bash
# Download dependency archives into deps-android/src/.
#
#   ./fetch.sh                 Download all batches
#   ./fetch.sh core            Download one batch
#   ./fetch.sh jansson ffmpeg  Download selected dependencies
# Set OBS_PROXY=direct for a direct connection, or provide a proxy URL.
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
  prox=()
  case "$url" in
    *github.com*)
      if [ "$PROXY" != "direct" ] && [ -n "$PROXY" ]; then
        prox=(--proxy "$PROXY")
      fi
      ;;
  esac
  echo "[GET ] $d $ver -> $fn"
  if ! curl -fL --retry 3 --retry-delay 2 -C - -sS "${prox[@]}" -o "$out.part" "$url"; then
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
