# deps-android  +
#
# 2026-09
# github.com        : WSL Windows  127.0.0.1:7892
# code.videolan.org :
# ffmpeg.org        :
# downloads.sourceforge.net :
# fetch.sh  github
#
# zlib  NDK sysroot  libz.a / zlib.h


# core    -> 1 libobs
# usb     -> 2 USB
# filters -> 3 /
# output  -> 4 /
DEP_BATCHES="core usb filters output"

dep_version() {
  case "$1" in
    simde)    echo 0.8.2 ;;
    uthash)   echo 2.3.0 ;;
    jansson)  echo 2.14 ;;
    nlohmann_json) echo 3.11.3 ;;
    x264)     echo master ;;
    ffmpeg)   echo 7.1.3 ;;
    libusb)   echo 1.0.28 ;;
    libjpeg-turbo) echo 3.1.0 ;;
    libuvc)   echo 0.0.7 ;;
    speexdsp) echo 1.2.1 ;;
    rnnoise)  echo master ;;
    freetype) echo 2.13.3 ;;
    mbedtls)  echo 3.6.4 ;;
    curl)     echo 8.15.0 ;;
    fdk-aac)  echo 2.0.3 ;;
    *)        echo "" ;;
  esac
}

dep_url() {
  local v
  v=$(dep_version "$1")
  case "$1" in
    simde)    echo "https://github.com/simd-everywhere/simde/archive/refs/tags/v${v}.tar.gz" ;;
    uthash)   echo "https://github.com/troydhanson/uthash/archive/refs/tags/v${v}.tar.gz" ;;
    jansson)  echo "https://github.com/akheron/jansson/archive/refs/tags/v${v}.tar.gz" ;;
    nlohmann_json) echo "https://github.com/nlohmann/json/archive/refs/tags/v${v}.tar.gz" ;;
    x264)     echo "https://code.videolan.org/videolan/x264/-/archive/${v}/x264-${v}.tar.bz2" ;;
    ffmpeg)   echo "https://ffmpeg.org/releases/ffmpeg-${v}.tar.xz" ;;
    libusb)   echo "https://github.com/libusb/libusb/archive/refs/tags/v${v}.tar.gz" ;;
    libjpeg-turbo) echo "https://github.com/libjpeg-turbo/libjpeg-turbo/archive/refs/tags/${v}.tar.gz" ;;
    libuvc)   echo "https://github.com/libuvc/libuvc/archive/refs/tags/v${v}.tar.gz" ;;
    speexdsp) echo "https://github.com/xiph/speexdsp/archive/refs/tags/SpeexDSP-${v}.tar.gz" ;;
    rnnoise)  echo "https://github.com/xiph/rnnoise/archive/refs/heads/${v}.tar.gz" ;;
    freetype) echo "https://downloads.sourceforge.net/project/freetype/freetype2/${v}/freetype-${v}.tar.gz" ;;
    mbedtls)  echo "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-${v}/mbedtls-${v}.tar.bz2" ;;
    curl)     echo "https://github.com/curl/curl/archive/refs/tags/curl-$(echo "$v" | tr '.' '_').tar.gz" ;;
    fdk-aac)  echo "https://github.com/mstorsjo/fdk-aac/archive/refs/tags/v${v}.tar.gz" ;;
    *)        echo "" ;;
  esac
}


dep_batch() {
  case "$1" in
    simde|uthash|jansson|nlohmann_json|x264|ffmpeg) echo core ;;
    libusb|libuvc|libjpeg-turbo)     echo usb ;;
    speexdsp|rnnoise|freetype)       echo filters ;;
    mbedtls|curl|fdk-aac)            echo output ;;
    *)                               echo unknown ;;
  esac
}


batch_deps() {
  case "$1" in
    core)    echo "simde uthash jansson nlohmann_json x264 ffmpeg" ;;
    usb)     echo "libusb libjpeg-turbo libuvc" ;;
    filters) echo "speexdsp rnnoise freetype" ;;
    output)  echo "mbedtls curl fdk-aac" ;;
    *)       echo "" ;;
  esac
}

dep_names() {
  local b
  for b in $DEP_BATCHES; do batch_deps "$b"; done | tr ' ' '\n' | grep -v '^$'
}
