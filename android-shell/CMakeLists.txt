cmake_minimum_required(VERSION 3.21)

project(obs_android_shell LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGLWidgets)

qt_standard_project_setup()

# ---------------------------------------------------------------------------
# libobs： WSL  .qoder/sync-obs-to-shell.sh
#   obs/<abi>/{lib/liblibobs.so, include/**, share/libobs/**}
#  =  obs_startup()， androiddeployqt  .so  APK  lib/<abi>/
# ---------------------------------------------------------------------------
set(OBS_PREBUILT "${CMAKE_CURRENT_SOURCE_DIR}/obs/${ANDROID_ABI}")
set(OBS_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/../deps-android/prebuilt/${ANDROID_ABI}")
if(NOT EXISTS "${OBS_PREBUILT}/lib/liblibobs.so")
  message(FATAL_ERROR
    " libobs ：${OBS_PREBUILT}\n"
    " WSL ： bash /mnt/d/OBS/.qoder/sync-obs-to-shell.sh ${ANDROID_ABI}")
endif()
#  dlopen （os_dlopen("libobs-opengl") → dlopen("libobs-opengl.so")），
# ， QT_ANDROID_EXTRA_LIBS  APK
if(NOT EXISTS "${OBS_PREBUILT}/lib/libobs-opengl.so")
  message(FATAL_ERROR
    "：${OBS_PREBUILT}/lib/libobs-opengl.so\n"
    " WSL  libobs-opengl， sync-obs-to-shell.sh ${ANDROID_ABI}")
endif()
# libobs  util/sse-intrin.h  #include <simde/x86/sse2.h>，
if(NOT EXISTS "${OBS_DEPS}/include/simde")
  message(FATAL_ERROR "：${OBS_DEPS}/include/simde（ deps-android/build.sh ${ANDROID_ABI}）")
endif()

add_library(libobs SHARED IMPORTED GLOBAL)
set_target_properties(libobs PROPERTIES
    IMPORTED_LOCATION "${OBS_PREBUILT}/lib/liblibobs.so"
    INTERFACE_INCLUDE_DIRECTORIES "${OBS_PREBUILT}/include;${OBS_DEPS}/include")

file(GLOB_RECURSE OBS_DATA_FILES CONFIGURE_DEPENDS "${OBS_PREBUILT}/share/libobs/*")

# ---------------------------------------------------------------------------
#  M3：（image-source  color source + obs-x264 + obs-encode-sink）
#    .so ：
#   1) Qt  :/obspluginlibs ——  OBS_ROOT_PATH/lib， libobs  glob
#      （：Qt6/AGP  useLegacyPackaging=false， lib/<abi>/ ，
#      dladdr  ".../base.apk!/lib/x86_64/libxxx.so" ， glob ）
#      Android 15  dlopen  .so， M3 ；
#      ， 2) + manifest  extractNativeLibs（legacy packaging）
#   2) EXTRA_LIBS ——  "lib" ，androiddeployqt
#      "The file name of external library ... must begin with \"lib\""（）；
#       libobs （obs-module.c:630  "lib"  %module%）
#   data ——  :/obsplugindata， OBS_ROOT_PATH/share/obs/obs-plugins/<module>
# ---------------------------------------------------------------------------
file(GLOB OBS_PLUGIN_LIBS CONFIGURE_DEPENDS "${OBS_PREBUILT}/obs-plugins/*.so")
file(GLOB_RECURSE OBS_PLUGIN_DATA_FILES CONFIGURE_DEPENDS "${OBS_PREBUILT}/share/obs/obs-plugins/*")
list(LENGTH OBS_PLUGIN_LIBS _obs_plugin_lib_count)
if(_obs_plugin_lib_count LESS 5)
  message(FATAL_ERROR
    "：${OBS_PREBUILT}/obs-plugins  ${_obs_plugin_lib_count}  .so（ libimage-source/libobs-x264/libobs-encode-sink/libandroid-audio/libandroid-capture ）\n"
    " WSL ： bash /mnt/d/OBS/.qoder/build-plugins.sh  sync-obs-to-shell.sh ${ANDROID_ABI}")
endif()

qt_add_executable(obs-shell
    main.cpp
    gles_probe.cpp
    obs_smoke.cpp
    obs_usb_host.cpp   #  2-3(A3)：Java UsbManager  ↔ libobs USB
    obs_audio_host.cpp #  2-4(A4)：Java AudioManager  ↔ libobs
    obs_display_host.cpp #  3 (S1)：Java SurfaceView  ↔ gs_init_data  ANativeWindow
    gl_share_probe.cpp     #  3-2 ： EGL  + QOpenGLWidget
)

# GLES  NDK  EGL/GLESv3， Qt
target_link_libraries(obs-shell PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::OpenGLWidgets
    EGL GLESv3 log android
    libobs)

# libobs  *.effect  Qt ， obs_smoke.cpp  OBS_ROOT_PATH
qt_add_resources(obs-shell "obsdata"
    PREFIX "/obsdata"
    BASE "${OBS_PREBUILT}/share/libobs"
    FILES ${OBS_DATA_FILES})

qt_add_resources(obs-shell "obsplugindata"
    PREFIX "/obsplugindata"
    BASE "${OBS_PREBUILT}/share/obs/obs-plugins"
    FILES ${OBS_PLUGIN_DATA_FILES})

#  .so ：libobs  glob ， M3
qt_add_resources(obs-shell "obspluginlibs"
    PREFIX "/obspluginlibs"
    BASE "${OBS_PREBUILT}/obs-plugins"
    FILES ${OBS_PLUGIN_LIBS})

set_target_properties(obs-shell PROPERTIES
    QT_ANDROID_EXTRA_LIBS "${OBS_PREBUILT}/lib/libobs-opengl.so;${OBS_PLUGIN_LIBS}"
    #  2 ：android/AndroidManifest.xml  RECORD_AUDIO（AAudio ）
    #  androiddeployqt ，
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
    QT_ANDROID_VERSION_NAME "0.1.0"
    QT_ANDROID_VERSION_CODE 1
    QT_ANDROID_COMPILE_SDK_VERSION 35
    QT_ANDROID_TARGET_SDK_VERSION 35
    QT_ANDROID_MIN_SDK_VERSION 29
)
