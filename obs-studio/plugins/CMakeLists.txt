cmake_minimum_required(VERSION 3.28...3.30)

option(ENABLE_PLUGINS "Enable building OBS plugins" ON)

if(NOT ENABLE_PLUGINS)
  set_property(GLOBAL APPEND PROPERTY OBS_FEATURES_DISABLED "Plugin Support")
  return()
endif()

set_property(GLOBAL APPEND PROPERTY OBS_FEATURES_ENABLED "Plugin Support")

if(OS_ANDROID)
  # ： add_obs_plugin()  PLATFORMS ，
  # ENABLE_PLUGINS=ON （obs-ffmpeg / text-freetype2 / rtmp-services /
  # obs-outputs … ）， return，：
  #   image-source     ——  1  5  color source（libobs ）
  #   obs-x264         ——  1 "x264 "
  #   obs-encode-sink  ——  obs_output  obs_encoder_start()（
  #                       libobs  .dynsym ）， sink
  #   android-audio    ——  2  1 ：AAudio （/）
  #   android-capture  ——  2  2 ：libuvc/libusb  UVC
  #   android-camera   —— P-17：（Camera2 NDK， native ， Java
  #                       ；"CAMERA " libobs ，
  #                        OBSAndroidPermissions.cpp）（b93 arm64，
  #                       .qoder/p17b-verify.sh）： OBS::libobs +  camera2ndk，
  #                       android-camera.so  DT_NEEDED  liblibobs/libcamera2ndk/libm/libdl/libc
  #                        —— camera2ndk  NDK ， linker ，
  #                        APK  .so，28  UNDEF  OBS ** 0 **
  #                       （" dlopen "），Camera2  7  ACameraManager_*/
  #                       ACameraMetadata_* ； android-plugin-modules.h  "android-camera"
  #   android-screen   —— P-18：（MediaProjection）： OBS::libobs
  #                       +  mediandk（AImageReader_* / AImage_*  libmediandk.so ，
  #                        linker ，APK  .so）
  #                       ** android**： ANativeWindow_toSurface，
  #                        OBSAndroidPermissions.cpp（ link libandroid）——
  #                       AImageReader_getWindow  void*
  #                       ：SAFE_MODULES  cmake
  #                       OBS_MODULES_ENABLED （frontend/CMakeLists.txt:125-127），
  #                        obs_add_safe_module / obs_add_core_module
  #                       （frontend/widgets/OBSBasic.cpp:225-259）⇒
  #                       ，，
  #   obs-transitions  ——  4 P-1：InitDefaultTransitions （ fade/slide/
  #                       swipe/luma_wipe/stinger） OBS::libobs， .so
  #                       data/*.effect  APK "Qt  → "
  #                       （obs_module_file  module->data_path，PackageManager
  #                        .so  nativeLibraryDir），
  #                       frontend/cmake/os-android.cmake  obsplugindata
  #                       OBSBasic.cpp  AddExtraModulePaths
  #   obs-filters      ——  4 P-1：/（…），
  #                       ""：
  #                       OBS::libobs， cmake/speexdsp.cmake  find_package(Libspeexdsp REQUIRED)
  #                        cmake/rnnoise.cmake  Librnnoise ——  .a
  #                       deps-android/prebuilt/<abi>/lib （libspeexdsp.a / librnnoise.a），
  #                        P-6 ：
  #   text-freetype2   ——  4 P-1：Freetype2 CMake （find_package(Freetype)
  #                        deps-android  include/freetype2 + libfreetype.a ；Fontconfig
  #                        Linux/FreeBSD/OpenBSD  find_package，Android ， 10
  #                       " fontconfig"）：target_sources
  #                       find-font*  PLATFORM_ID  Android ，
  #                       get_font_path/load_os_font_list/free_os_font_list  .so，
  #                       dlopen  ——  find-font-android.c（ /system/fonts
  #                       + ， find-font.c） libfreetype.a  bionic
  #                       libc （ gzip png/bz2/brotli）
  # ，
  add_subdirectory(image-source)
  add_subdirectory(obs-x264)
  add_subdirectory(obs-encode-sink)
  add_subdirectory(android-audio)
  add_subdirectory(android-capture)
  add_subdirectory(android-camera)
  add_subdirectory(android-screen)
  #   nikon-source     —— Nikon Webcam （Z ， PTP/MTP  libusb
  #                       Live View JPEG，turbojpeg  BGRA ） android-capture
  #                       ： deps  libusb-1.0.a + libturbojpeg.a， libandroid，
  #                       APK  .so；
  add_subdirectory(nikon-source)
  add_subdirectory(obs-transitions)
  add_subdirectory(obs-filters)
  add_subdirectory(text-freetype2)
  #   rtmp-services    ——  4 P-2： rtmp_common / rtmp_custom
  #                       "" obs_get_source_by_id("rtmp_common") ，
  #                        OBSBasic::GetService()  NULL（P-3 ）
  #                       CMake ：①OS_ANDROID  ENABLE_SERVICE_UPDATES=OFF；
  #                       ② add_subdirectory(shared/file-updater)（ INTERFACE ，
  #                        file-updater.c  CURL::libcurl —— （
  #                       ），curl  deps-android  CA ）；③ plugins/rtmp-services/file-updater-android-stub.c
  #                        update_info_create/create_single/destroy ——  destroy
  #                       service-specific/{service-ingest,dacast}.c  obs_module_unload()
  #                       （ ENABLE_SERVICE_UPDATES ），""
  #                       ， NULL ""
  #                       ： INTERFACE **** —— libcurl
  #                        file-updater  INTERFACE_LINK_LIBRARIES  rtmp-services ，
  #                        service-specific/{nimotv,showroom}.c  curl_easy_* ，
  #                        8  `undefined symbol: curl_easy_*` ⇒ Android
  #                       find_package(CURL REQUIRED)  CURL::libcurl（deps-android
  #                       libcurl.a / mbedtls ；curl_obs_set_revoke_setting ，）
  #                       ：services.json ****（data/services.json，127,825 ，
  #                       format_version=5，83 ； 32-PKG  package.json + services.json），
  #                        ——  rtmp_common_url()  Twitch/IVS "auto"  Dacast
  #                       ， __ANDROID__
  #                       （load_*_data  ENABLE_SERVICE_UPDATES service_ingests_refresh
  #                       dacast_ingests_load_data  busy-wait）， P-3
  add_subdirectory(rtmp-services)
  #   obs-outputs      ——  4 P-5：`obs_module_load()`  5
  #                       rtmp_output / null_output / flv_output / mp4_output / mov_output
  #                       （`plugins/obs-outputs/obs-outputs.c:58-62`）：
  #                       ① rtmp-services ""，RTMP
  #                          （P-2  83  JSON =0）；
  #                       ②  muxer（mp4/flv/mov ），**** obs-ffmpeg-mux
  #                          （ 8：Android  fork+exec ）
  #                       ：MbedTLS 3 + ZLIB + jansson  find_package
  #                       deps-android/prebuilt/<abi> （MbedTLS::mbedtls
  #                       lib/cmake/MbedTLS ， mbedcrypto/mbedx509/everest/p256m），
  #                        OBJECT  happy-eyeballs / opts-parser / bpm（）
  #                       Windows  `rtmp-windows.c`  `#ifdef _WIN32` ，
  #                        target_sources  TU，
  add_subdirectory(obs-outputs)
  #   obs-ffmpeg       ——  4 P-6：FFmpeg //****：
  #                       `aac_encoder_info`（id = ffmpeg_aac） obs_module_load()
  #                       （plugins/obs-ffmpeg/obs-ffmpeg-audio-encoders.c:466）libobs
  #                        ⇒  aac，
  #                       SimpleOutput.cpp:206  throw，
  #                       /；""
  #                       （OBSBasicSettings.cpp:5004）"" CodecMissingOnExit（P-4 ）
  #                        ffmpeg_source（）
  #                       ffmpeg_output/ffmpeg_muxer/ffmpeg_mpegts_muxer/ffmpeg_hls_muxer/replay_buffer
  #                       CMake （ plugins/obs-ffmpeg/CMakeLists.txt）：
  #                       ①OS_ANDROID  ENABLE_NEW_MPEGTS_OUTPUT=OFF ——
  #                          cmake/dependencies.cmake  find_package(Librist/Libsrt REQUIRED)
  #                           deps-android ； obs-ffmpeg-mpegts.c ，
  #                          ffmpeg_mpegts_muxer  obs-ffmpeg-mux.c:884
  #                          #ifndef NEW_MPEGTS_OUTPUT （ id ）
  #                       ② add_subdirectory(ffmpeg-mux)（ 8：Android  fork+exec
  #                          ） target  OBS::ffmpeg-mux，
  #                          INTERFACE  rtmp-services
  #                       ③ log/android/mediandk  -Wl,--exclude-libs,ALL：FFmpeg
  #                          deps-android **** .a（libobs  libobs/cmake/os-android.cmake
  #                          ）， x86/arm  adrp+add ，
  #                           exclude  R_AARCH64_ADR_PREL_PG_HI21
  #                       ：obs-ffmpeg.c  VAAPI  !defined(__ANDROID__)
  #                       ：ffmpeg_muxer ， start  obs-ffmpeg-mux
  #                        ⇒  Android ， obs-outputs
  #                       （P-5 ）， 7  ffmpeg muxer
  #                       （mkv/flv/mov/mpegts/hls…） Android  ——  P-6
  add_subdirectory(obs-ffmpeg)
  return()
endif()

macro(check_obs_browser)
  if((OS_WINDOWS AND CMAKE_VS_PLATFORM_NAME MATCHES "(ARM64|x64)") OR OS_MACOS OR OS_LINUX)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/obs-browser/CMakeLists.txt")
      message(FATAL_ERROR "Required submodule 'obs-browser' not available.")
    else()
      add_subdirectory(obs-browser)
    endif()
  else()
    add_custom_target(obs-browser)
    target_disable(obs-browser)
  endif()
endmacro()

macro(check_obs_websocket)
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/obs-websocket/CMakeLists.txt")
    message(FATAL_ERROR "Required submodule 'obs-websocket' not available.")
  else()
    add_subdirectory(obs-websocket)
  endif()
endmacro()

# Add plugins in alphabetical order to retain order in IDE projects
add_obs_plugin(
    aja
    PLATFORMS WINDOWS MACOS LINUX
    WITH_MESSAGE
)
add_obs_plugin(aja-output-ui PLATFORMS WINDOWS MACOS LINUX WITH_MESSAGE)
add_obs_plugin(coreaudio-encoder PLATFORMS WINDOWS MACOS)
add_obs_plugin(
    decklink
    PLATFORMS WINDOWS MACOS LINUX
    WITH_MESSAGE
)
add_obs_plugin(
    decklink-captions
    PLATFORMS WINDOWS MACOS LINUX
    WITH_MESSAGE
)
add_obs_plugin(
    decklink-output-ui
    PLATFORMS WINDOWS MACOS LINUX
    WITH_MESSAGE
)
add_obs_plugin(
    frontend-tools
    PLATFORMS WINDOWS MACOS LINUX
    WITH_MESSAGE
)
add_obs_plugin(image-source)
add_obs_plugin(linux-alsa PLATFORMS LINUX FREEBSD OPENBSD)
add_obs_plugin(linux-capture PLATFORMS LINUX FREEBSD OPENBSD)
add_obs_plugin(linux-jack PLATFORMS LINUX FREEBSD OPENBSD)
add_obs_plugin(linux-pipewire PLATFORMS LINUX FREEBSD OPENBSD)
add_obs_plugin(linux-pulseaudio PLATFORMS LINUX FREEBSD OPENBSD)
add_obs_plugin(linux-v4l2 PLATFORMS LINUX FREEBSD OPENBSD)
add_obs_plugin(mac-avcapture PLATFORMS MACOS)
add_obs_plugin(mac-capture PLATFORMS MACOS)
add_obs_plugin(mac-syphon PLATFORMS MACOS)
add_obs_plugin(mac-videotoolbox PLATFORMS MACOS)
add_obs_plugin(mac-virtualcam PLATFORMS MACOS)
add_obs_plugin(nv-filters PLATFORMS WINDOWS)

check_obs_browser()

add_obs_plugin(obs-ffmpeg)
add_obs_plugin(obs-filters)
add_obs_plugin(obs-libfdk)
add_obs_plugin(obs-nvenc PLATFORMS WINDOWS LINUX)
add_obs_plugin(obs-outputs)
add_obs_plugin(
    obs-qsv11
    PLATFORMS WINDOWS LINUX
    ARCHITECTURES x64 x86_64
)
add_obs_plugin(obs-text PLATFORMS WINDOWS)
add_obs_plugin(obs-transitions)
add_obs_plugin(
    obs-vst
    PLATFORMS WINDOWS MACOS LINUX
    WITH_MESSAGE
)
add_obs_plugin(obs-webrtc)

check_obs_websocket()

add_obs_plugin(obs-x264)
add_obs_plugin(oss-audio PLATFORMS FREEBSD OPENBSD)
add_obs_plugin(rtmp-services)
add_obs_plugin(sndio PLATFORMS LINUX FREEBSD OPENBSD)
add_obs_plugin(text-freetype2)
add_obs_plugin(vlc-video WITH_MESSAGE)
add_obs_plugin(win-capture PLATFORMS WINDOWS)
add_obs_plugin(win-dshow PLATFORMS WINDOWS)
add_obs_plugin(win-wasapi PLATFORMS WINDOWS)
