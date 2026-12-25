cmake_minimum_required(VERSION 3.28...3.30)

option(ENABLE_FFMPEG_LOGGING "Enables obs-ffmpeg logging" OFF)

#  4 P-6：Android " SRT/RIST mpegts " ——
# cmake/dependencies.cmake  ON  Librist + Libsrt  target，
# FATAL_ERROR（"Disable this error by setting ENABLE_NEW_MPEGTS_OUTPUT to OFF"，），
#  deps-android/prebuilt/<abi>/lib （ mbedtls/curl/jansson/x264/ffmpeg/…）
# ：obs-ffmpeg-mpegts.c `ffmpeg_mpegts_muxer` **** ——
#  obs-ffmpeg-mux.c:884 `#ifndef NEW_MPEGTS_OUTPUT` ，
#  mpegts " ffmpeg_muxer "（ Android ， ffmpeg-mux ）
if(OS_ANDROID)
  set(ENABLE_NEW_MPEGTS_OUTPUT OFF)
endif()

option(ENABLE_NEW_MPEGTS_OUTPUT "Use native SRT/RIST mpegts output" ON)

if(OS_LINUX OR OS_WINDOWS)
  option(ENABLE_FFMPEG_NVENC "Enable legacy FFmpeg NVENC encoder" OFF)
endif()

include(cmake/dependencies.cmake)

add_library(obs-ffmpeg MODULE)
add_library(OBS::ffmpeg ALIAS obs-ffmpeg)

#  8：Android  `obs-ffmpeg-mux` **** `ffmpeg_muxer`
#  os_process_start + ，Android（ SELinux/
# fork+exec ） target ——  target  `OBS::ffmpeg-mux`（
# ， INTERFACE ， rtmp-services  file-updater
# ），； `ffmpeg_muxer` ****
# （obs-ffmpeg-mux.c ， NEW_MPEGTS_OUTPUT ）⇒
# obs-outputs （ `hybrid_mp4` → `mp4_output`，P-5 ）
if(NOT OS_ANDROID)
  add_subdirectory(ffmpeg-mux)
endif()

target_sources(
  obs-ffmpeg
  PRIVATE
    $<$<BOOL:${ENABLE_FFMPEG_LOGGING}>:obs-ffmpeg-logging.c>
    $<$<BOOL:${ENABLE_FFMPEG_NVENC}>:obs-ffmpeg-nvenc.c>
    $<$<BOOL:${ENABLE_NEW_MPEGTS_OUTPUT}>:obs-ffmpeg-mpegts.c>
    $<$<BOOL:${ENABLE_NEW_MPEGTS_OUTPUT}>:obs-ffmpeg-rist.h>
    $<$<BOOL:${ENABLE_NEW_MPEGTS_OUTPUT}>:obs-ffmpeg-srt.h>
    $<$<BOOL:${ENABLE_NEW_MPEGTS_OUTPUT}>:obs-ffmpeg-url.h>
    $<$<PLATFORM_ID:Linux,FreeBSD,OpenBSD>:obs-ffmpeg-vaapi.c>
    $<$<PLATFORM_ID:Linux,FreeBSD,OpenBSD>:vaapi-utils.c>
    $<$<PLATFORM_ID:Linux,FreeBSD,OpenBSD>:vaapi-utils.h>
    obs-ffmpeg-audio-encoders.c
    obs-ffmpeg-av1.c
    obs-ffmpeg-compat.h
    obs-ffmpeg-formats.h
    obs-ffmpeg-openh264.c
    obs-ffmpeg-hls-mux.c
    obs-ffmpeg-mux.c
    obs-ffmpeg-mux.h
    obs-ffmpeg-output.c
    obs-ffmpeg-output.h
    obs-ffmpeg-source.c
    obs-ffmpeg-video-encoders.c
    obs-ffmpeg.c
)

target_compile_options(obs-ffmpeg PRIVATE $<$<COMPILE_LANG_AND_ID:C,AppleClang,Clang>:-Wno-shorten-64-to-32>)
target_compile_definitions(
  obs-ffmpeg
  PRIVATE
    $<$<BOOL:${ENABLE_FFMPEG_LOGGING}>:ENABLE_FFMPEG_LOGGING>
    $<$<BOOL:${ENABLE_FFMPEG_NVENC}>:ENABLE_FFMPEG_NVENC>
    $<$<BOOL:${ENABLE_NEW_MPEGTS_OUTPUT}>:NEW_MPEGTS_OUTPUT>
)

target_link_libraries(
  obs-ffmpeg
  PRIVATE
    OBS::libobs
    OBS::media-playback
    OBS::opts-parser
    FFmpeg::avcodec
    FFmpeg::avfilter
    FFmpeg::avformat
    FFmpeg::avdevice
    FFmpeg::avutil
    FFmpeg::swscale
    FFmpeg::swresample
    $<$<PLATFORM_ID:Windows>:OBS::w32-pthreads>
    $<$<PLATFORM_ID:Windows>:ws2_32>
    $<$<PLATFORM_ID:Linux,FreeBSD,OpenBSD>:Libva::va>
    $<$<PLATFORM_ID:Linux,FreeBSD,OpenBSD>:Libva::drm>
    $<$<PLATFORM_ID:Linux,FreeBSD,OpenBSD>:Libpci::pci>
    $<$<PLATFORM_ID:Linux,FreeBSD,OpenBSD>:Libdrm::Libdrm>
    $<$<BOOL:${ENABLE_NEW_MPEGTS_OUTPUT}>:Librist::Librist>
    $<$<BOOL:${ENABLE_NEW_MPEGTS_OUTPUT}>:Libsrt::Libsrt>
)

if(OS_WINDOWS)
  if(CMAKE_VS_PLATFORM_NAME STREQUAL x64)
    target_sources(obs-ffmpeg PRIVATE texture-amf-opts.hpp texture-amf.cpp)
    target_link_libraries(obs-ffmpeg PRIVATE AMF::AMF)
  endif()

  configure_file(cmake/windows/obs-module.rc.in obs-ffmpeg.rc)
  target_sources(obs-ffmpeg PRIVATE obs-ffmpeg.rc)
endif()

set_target_properties_obs(obs-ffmpeg PROPERTIES FOLDER plugins/obs-ffmpeg PREFIX "")

if(OS_ANDROID)
  #  FFmpeg ** .so**， libobs  Android
  # （）：
  # ①  `log android mediandk` —— libavcodec  `--enable-mediacodec` ，
  #    AMediaCodec_*/AMediaFormat_*（NDK  libmediandk.so，minSdk 29 ）
  #    ANativeWindow_*（libandroid.so），NDK  liblog libobs/cmake/os-android.cmake:31
  #     frontend/cmake/os-android.cmake:49
  # ② `-Wl,--exclude-libs,ALL` ——  FFmpeg  adrp+add  ff_* ，
  #     .dynsym ，lld
  #    `relocation R_AARCH64_ADR_PREL_PG_HI21 cannot be used against symbol`（libobs ，
  #     os-android.cmake:33-36 ）
  # ③ `ZLIB::ZLIB`  `camera2ndk` —— build 48 ， **build.ninja  LINK_FLAGS
  #     NDK  `-Wl,--no-undefined`** （"dlopen "
  #    ，）：
  #      · `inflate/inflateReset/deflate/deflateBound/uncompress` ⇒  FFmpeg  muxer/demuxer
  #        （matroska  zlib ） zliblibobs  obs-outputs
  #        `find_package(ZLIB REQUIRED)` + `ZLIB::ZLIB`（libobs/CMakeLists.txt:15,253；
  #        plugins/obs-outputs/CMakeLists.txt:6,83），， NDK sysroot
  #        libz.so
  #      · `ACameraManager_* / ACaptureSession* / ACameraDevice_* / ACameraMetadata_*` ⇒
  #        deps-android  FFmpeg  Android Camera2 ， **libavdevice.a**
  #        （llvm-nm --undefined-only ；obs-ffmpeg  shared/media-playback
  #        INTERFACE  FFmpeg::avdevice， libobs  avdevice，）
  #        NDK  libcamera2ndk.so（API 24+，）
  #    ""： `.qoder/p6-undef-scan.sh`
  #     + libobs.so  +  NDK .so， zlib/Camera2  4
  #    `__*tf3` （clang  libclang_rt ，）
  find_package(ZLIB REQUIRED)
  target_link_libraries(obs-ffmpeg PRIVATE log android mediandk ZLIB::ZLIB camera2ndk)
  target_link_options(obs-ffmpeg PRIVATE -Wl,--exclude-libs,ALL)
endif()
