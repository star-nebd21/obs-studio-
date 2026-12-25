cmake_minimum_required(VERSION 3.28...3.30)

add_library(android-camera MODULE)
add_library(OBS::android-camera ALIAS android-camera)

target_sources(android-camera PRIVATE camera2-input.c)
target_link_libraries(android-camera PRIVATE OBS::libobs)

if(OS_ANDROID)
  # Camera2 NDK ——  os-android.cmake:49  mediandk/android ，
  # NDK  <sysroot>/usr/lib/<triple>/30/libcamera2ndk.so ****：
  #  DT_NEEDED ， linker  ⇒ （）
  # libcamera2ndk.so  APK， obs-ffmpeg  .so
  #
  #  mediandk  c  AImageReader_* / AImage_*（ libmediandk.so ）
  # **** android（ANativeWindow_*）： AImageReader_getWindow
  # ANativeWindow ， ANativeWindow_*  —— ，
  # （ P-18  ANativeWindow_toSurface），
  target_link_libraries(android-camera PRIVATE camera2ndk mediandk)
endif()

set_target_properties_obs(android-camera PROPERTIES FOLDER plugins/android-camera PREFIX "")
