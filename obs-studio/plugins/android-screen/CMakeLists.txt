cmake_minimum_required(VERSION 3.28...3.30)

add_library(android-screen MODULE)
add_library(OBS::android-screen ALIAS android-screen)

target_sources(android-screen PRIVATE screen-capture.c)
target_link_libraries(android-screen PRIVATE OBS::libobs)

if(OS_ANDROID)
  #  mediandk： AImageReader_* / AImage_*（ libmediandk.so ），
  # " APK" ../android-camera/CMakeLists.txt:10-18
  #
  # **** android（ANativeWindow_*）—— " ANativeWindow_toSurface
  # "，： OBSAndroidPermissions.cpp（
  # link libandroid， build.ninja  frontend/libobs_*.so  -landroid）
  # AImageReader_getWindow  ANativeWindow ， ANativeWindow_* ，
  #  android ，
  target_link_libraries(android-screen PRIVATE mediandk)
endif()

set_target_properties_obs(android-screen PROPERTIES FOLDER plugins/android-screen PREFIX "")
