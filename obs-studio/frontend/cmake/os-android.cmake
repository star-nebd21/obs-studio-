# OBS CMake Android frontend platform module
#
#  os-linux.cmake "Android # os-linux.cmake "Android  Qt "
# * Qt6DBus       $Qt/6.9.3/android_*/lib/cmake/  Concurrent/Core/Gui/
#                     Network/OpenGL/OpenGLWidgets/PrintSupport/Svg/SvgWidgets/Widgets/Xml），
# platform-x11.cpp  XDG portal  Qt::DBus
# * Libpci        Android  PCI system-info
# * Python         6  cmake/android/defaults.cmake
# * metainfo/desktop/ install  FHS Android

target_sources(
  obs-studio
  PRIVATE
    utility/AndroidRuntimeBootstrap.cpp
    utility/CrashHandler_Android.cpp
    utility/NativeEventFilter.cpp
    utility/platform-android.cpp
    utility/system-info-android.cpp
    # B3-2 B-1  Java SurfaceView  ANativeWindow
    # Java  cmake/android/java/com/obsproject/studio/ObsDisplayHost.java
    # androiddeployqt  QT_ANDROID_PACKAGE_SOURCE_DIR  java/
    widgets/OBSAndroidDisplay.cpp
    # 3-5/Java  cmake/android/java/.../ObsForegroundService.java
    widgets/OBSAndroidKeepAlive.cpp
    # 3-5Java  .../ObsPermissionHost.java
    widgets/OBSAndroidPermissions.cpp
    # USB host obs_android_usb_*Java  .../ObsUsbHost.java
    # android-shell/obs_usb_host.cpp  android-capture  UVC
    widgets/OBSAndroidUsb.cpp
# 3-4 "openUrl()"  Android  +
    widgets/OBSAndroidPath.cpp
)

target_compile_definitions(
  obs-studio
  PRIVATE OBS_INSTALL_PREFIX="${OBS_INSTALL_PREFIX}" $<$<BOOL:${ENABLE_PORTABLE_CONFIG}>:ENABLE_PORTABLE_CONFIG>
)

# # "" = pass-6  ld.lld
# llvm-nm /
#
# 1) swresamplefrontend/CMakeLists.txt:12  avcodec/avutil/avformat
# FFmpeg  libavcodec.so Android  FFmpeg
# .alibavcodec.a  1  swr_convert  libswresample.a
# swresample
# FindFFmpeg  `NOT TARGET`
#
# 2) mediandk / androidlibavcodec  --enable-mediacodec  AMediaFormat_*
# NDK libmediandk.soapi 29+ ANativeWindow_*libandroid.so
# libobs  os-android.cmake  PRIVATE
find_package(FFmpeg REQUIRED COMPONENTS swresample)
target_link_libraries(obs-studio PRIVATE FFmpeg::swresample mediandk android)

# 3)  FFmpeg ****3-2  3-1
# ld.lld
#      relocation R_X86_64_PC32 cannot be used against symbol 'ff_pb_15'; recompile with -fPIC
# PIC`~/deps-work/src/x86_64/ffmpeg/config.h`  `#define CONFIG_PIC 1`
# libavcodec.a  79,579  `R_X86_64_PC32`arm64  0 aarch64
# ADR_PREL_PG_HI21    x86_64 `ff_pb_*`/`ff_pw_*`
# ****PC
#     `.so` "PC  +  # `.so` "PC  +  DSO "
# FFmpeg   "3-1
# "****
#
# `--exclude-libs,ALL` .dynsym
# .o
# rc=122  error
# -Wl,-Bsymbolic     rc=096,071,056 B.dynsym  ff_* 5,731
# --exclude-libs,ALL rc=095,534,888 B.dynsym  ff_* **0**
# `main`FUNC GLOBAL DEFAULTJava  dlsym
# GLOBAL/WEAK  11,853  3,941   " APK
# "
target_link_options(obs-studio PRIVATE -Wl,--exclude-libs,ALL)

# ---------------------------------------------------------------------------
# 3-2  APK
#
# qt_add_executable  Android
# MODULE  rundir/bin/obs  ELF  frontend/libobs_<abi>.so
# SUFFIX  qt6_android_apply_arch_suffix  _<abi>.so Qt6AndroidMacros.cmake:466-483
#
# **** rundirrundir  ninja target  copy
# qt_add_resources  FILES  configure    configure  rundir
# .qoder/sync-obs-to-shell.sh" libobs-opengl
# .effect"
# ---------------------------------------------------------------------------
set(_obs_lib_data "${CMAKE_SOURCE_DIR}/libobs/data")
set(_frontend_data "${CMAKE_CURRENT_SOURCE_DIR}/data")

file(GLOB_RECURSE _obs_lib_data_files CONFIGURE_DEPENDS "${_obs_lib_data}/*")
file(GLOB_RECURSE _frontend_data_files CONFIGURE_DEPENDS "${_frontend_data}/*")
list(LENGTH _obs_lib_data_files _obs_lib_data_count)
list(LENGTH _frontend_data_files _frontend_data_count)
if(_obs_lib_data_count EQUAL 0)
  message(FATAL_ERROR "3-2 ${_obs_lib_data}   APK  libobs")
endif()
if(_frontend_data_count EQUAL 0)
  message(FATAL_ERROR "3-2 ${_frontend_data}   APK  locale/")
endif()
message(STATUS "3-2  libobs/data=${_obs_lib_data_count} frontend/data=${_frontend_data_count}")

# :/obsdata -> $OBS_ROOT_PATH/share/libobsobs-android.c  find_libobs_data_file
qt_add_resources(
  obs-studio "obsdata"
  PREFIX "/obsdata"
  BASE "${_obs_lib_data}"
  FILES ${_obs_lib_data_files})

# :/obsfrontenddata -> $OBS_ROOT_PATH/share/obs/obs-studio
# platform-android.cpp  GetDataFilePath  <root>/$OBS_DATA_PATH/obs-studio/
# OBS_DATA_PATH = share/obs
qt_add_resources(
  obs-studio "obsfrontenddata"
  PREFIX "/obsfrontenddata"
  BASE "${_frontend_data}"
  FILES ${_frontend_data_files})

# :/obsplugindata/<> -> $OBS_ROOT_PATH/share/obs/obs-plugins/<>
#
# .effect / locale / luma_wipes .so  nativeLibraryDir
# PackageManager  APK  lib/<abi>/  .so
# obs_module_file()  os_file_exists() stat :/...
# libobs/ Qt
# OBS_MODULES_ENABLED   CMakeLists.txt  add_subdirectory(plugins)
# add_subdirectory(frontend)  .so
# libobs/obs-module.c  process_found_module  name data
get_property(_obs_plugin_modules GLOBAL PROPERTY OBS_MODULES_ENABLED)
set(_obs_plugin_data_dirs "")
set(OBS_ANDROID_PLUGIN_MODULE_ENTRIES "")
foreach(_m IN LISTS _obs_plugin_modules)
  string(APPEND OBS_ANDROID_PLUGIN_MODULE_ENTRIES "  \"${_m}\",\n")
  get_target_property(_m_src ${_m} SOURCE_DIR)
  if(_m_src AND EXISTS "${_m_src}/data")
    file(GLOB_RECURSE _m_files CONFIGURE_DEPENDS "${_m_src}/data/*")
    list(LENGTH _m_files _m_count)
    if(_m_count GREATER 0)
      string(REGEX REPLACE "[^A-Za-z0-9_]" "_" _m_name ${_m})
      qt_add_resources(
        obs-studio "obsplugindata_${_m_name}"
        PREFIX "/obsplugindata/${_m}"
        BASE "${_m_src}/data"
        FILES ${_m_files})
      list(APPEND _obs_plugin_data_dirs "${_m}(${_m_count})")
    endif()
  endif()
endforeach()
list(JOIN _obs_plugin_data_dirs " " _obs_plugin_data_dirs)
message(STATUS "P-1  APK  = ${_obs_plugin_data_dirs} ${_obs_plugin_modules}")

# OBSApp::loadAppModules()  Android  dlopen
# "APK obs"—— ：，# " APK obs"
# channel 0  3-4
string(STRIP "${OBS_ANDROID_PLUGIN_MODULE_ENTRIES}" OBS_ANDROID_PLUGIN_MODULE_ENTRIES)
configure_file(cmake/templates/android-plugin-modules.h.in android-plugin-modules.h NEWLINE_STYLE LF)
list(LENGTH _obs_plugin_modules _obs_plugin_module_count)
message(STATUS "P-1 android-plugin-modules.h =${_obs_plugin_module_count}")

# obs_reset_video  os_dlopen("libobs-opengl")
# EXTRA_LIBS  androiddeployqt  APK  lib/<abi>/ lib
# androiddeployqt  EXTRA_LIBS  "lib"
# android-shell/CMakeLists.txt:51-53
set(_extra_libs "")
if(TARGET OBS::libobs-opengl)
  get_target_property(_gs_dir OBS::libobs-opengl BINARY_DIR)
  set(_gs_backend "${_gs_dir}/libobs-opengl.so")
  list(APPEND _extra_libs "${_gs_backend}")
  message(STATUS "3-2  APK = ${_gs_backend}")
else()
  message(WARNING "3-2  OBS::libobs-opengl   APK obs_reset_video")
endif()

# .so  EXTRA_LIBS lib androiddeployqt
# .qoder/build-frontend-apk.sh  rundir/lib/obs-plugins/*.so  libs/<abi>/
# androiddeployqt  android-package-source-directory  gradle jniLibs  APK
set_target_properties(
  obs-studio
  PROPERTIES
    QT_ANDROID_EXTRA_LIBS "${_extra_libs}"
    # FileProvider  paths  cmake/android/
    # androiddeployqt  android-shell
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/cmake/android"
    QT_ANDROID_VERSION_NAME "0.1.0"
    QT_ANDROID_VERSION_CODE 1
    QT_ANDROID_COMPILE_SDK_VERSION 35
    QT_ANDROID_TARGET_SDK_VERSION 35
    QT_ANDROID_MIN_SDK_VERSION 29)

